/********************************************************************************
 * Copyright (c) 2026 Contributors to the Eclipse Foundation
 *
 * See the NOTICE file(s) distributed with this work for additional
 * information regarding copyright ownership.
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/
#include "score/time_slave/src/application/configuration/config_parser.h"

#include "score/time_slave/src/application/configuration/config_schema_table.h"

#include "score/json/json_parser.h"
#include "score/mw/log/logging.h"
#include "score/time_slave/src/common/logging_contexts.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace score
{
namespace ts
{
namespace
{

using JsonObject = score::json::Object;

namespace cs = config_schema;

/// True if every value in the schema range of @p prop fits into the C++ field type @p T.
/// The schema table cannot name the C++ types, so these checks name the fields via decltype.
template <typename T>
constexpr bool FitsIn(const cs::IntProperty& prop)
{
    return prop.min >= std::numeric_limits<T>::min() && prop.max <= std::numeric_limits<T>::max();
}

static_assert(FitsIn<decltype(details::GptpEngineOptions::domain_number)>(cs::kDomainNumber),
              "schema range of domain_number does not fit its field");
static_assert(FitsIn<decltype(details::GptpEngineOptions::pdelay_req_interval_ms)>(cs::kPdelayReqIntervalMs),
              "schema range of pdelay_req_interval_ms does not fit its field");
static_assert(FitsIn<decltype(details::GptpEngineOptions::pdelay_warmup_ms)>(cs::kPdelayWarmupMs),
              "schema range of pdelay_warmup_ms does not fit its field");
static_assert(FitsIn<decltype(details::GptpEngineOptions::sync_timeout_ms)>(cs::kSyncTimeoutMs),
              "schema range of sync_timeout_ms does not fit its field");
static_assert(FitsIn<decltype(details::GptpEngineOptions::follow_up_timeout_ms)>(cs::kFollowUpTimeoutMs),
              "schema range of follow_up_timeout_ms does not fit its field");
static_assert(FitsIn<decltype(details::GptpEngineOptions::jump_future_threshold_ns)>(cs::kJumpFutureThresholdNs),
              "schema range of jump_future_threshold_ns does not fit its field");
static_assert(FitsIn<decltype(details::PhcConfig::step_threshold_ns)>(cs::kPhcStepThresholdNs),
              "schema range of step_threshold_ns does not fit its field");

/// True if @p value is a JSON boolean. score::json::Any::As<bool>() also converts JSON numbers,
/// so numbers must be rejected before the bool conversion is trusted.
bool IsJsonBool(const score::json::Any& value)
{
    return !value.As<score::json::Number>().has_value() && value.As<bool>().has_value();
}

/// Reads the properties of one JSON object and records every violation of the schema in
/// @c errors (it never stops at the first one, and never applies an invalid value).
///
/// Types are checked strictly: score::json::Any::As<arithmetic>() converts JSON booleans to
/// numbers and numbers to booleans, which the schema forbids, so the stored kind is checked first.
/// Finish() rejects keys the schema does not declare ("additionalProperties": false).
class JsonObjectReader
{
  public:
    template <std::size_t N>
    JsonObjectReader(const JsonObject& obj,
                     std::string_view scope,
                     const std::array<std::string_view, N>& schema_keys,
                     std::vector<std::string>& errors)
        : obj_{obj}, scope_{scope}, keys_begin_{schema_keys.begin()}, keys_end_{schema_keys.end()}, errors_{errors}
    {
    }

    /// Read a string property; leaves @p out unchanged if the key is missing or invalid.
    void ReadString(const cs::StringProperty& prop, std::string& out)
    {
        const auto* value = Find(prop.key);
        if (value == nullptr)
        {
            return;
        }
        const auto result = value->As<std::string_view>();
        if (!result.has_value())
        {
            Error(prop.key, "has wrong type: expected string");
            return;
        }
        out = std::string{result.value()};
    }

    /// Read an integer property and validate it against the schema range; leaves @p out
    /// unchanged if the key is missing or invalid. The static_asserts above the reader check that
    /// each schema range fits into its destination type.
    template <typename T>
    void ReadInt(const cs::IntProperty& prop, T& out)
    {
        const auto* value = Find(prop.key);
        if (value == nullptr)
        {
            return;
        }
        // Number::As<int64_t>() is a lossless cast: it rejects fractional and out-of-int64 values.
        const auto number = value->As<score::json::Number>();
        if (!number.has_value())
        {
            Error(prop.key, "has wrong type: expected integer");
            return;
        }
        const auto result = number.value().get().As<std::int64_t>();
        if (!result.has_value())
        {
            Error(prop.key, "has wrong type: expected integer");
            return;
        }
        if (result.value() < prop.min || result.value() > prop.max)
        {
            Error(prop.key,
                  "is out of range: " + std::to_string(result.value()) + " not in [" + std::to_string(prop.min) + ", " +
                      std::to_string(prop.max) + "]");
            return;
        }
        out = static_cast<T>(result.value());
    }

    /// Read a bool property; leaves @p out unchanged if the key is missing or invalid.
    void ReadBool(const cs::BoolProperty& prop, bool& out)
    {
        const auto* value = Find(prop.key);
        if (value == nullptr)
        {
            return;
        }
        if (!IsJsonBool(*value))
        {
            Error(prop.key, "has wrong type: expected boolean");
            return;
        }
        out = value->As<bool>().value();
    }

    /// Open a nested object property as a reader of its own, which reports into the same error
    /// list. Returns nullopt if the key is missing; a value that is not an object is reported.
    template <std::size_t N>
    std::optional<JsonObjectReader> NestedReader(std::string_view key, const std::array<std::string_view, N>& keys)
    {
        const auto* value = Find(key);
        if (value == nullptr)
        {
            return std::nullopt;
        }
        const auto result = value->As<JsonObject>();
        if (!result.has_value())
        {
            Error(key, "has wrong type: expected object");
            return std::nullopt;
        }
        return JsonObjectReader{result.value().get(), key, keys, errors_};
    }

    /// Call after all properties were read. Reports keys in the object that the schema does not
    /// declare, and keys the schema table declares that the parser never asked for (a missing
    /// Read* call, which would otherwise ignore that key's value without any error).
    void Finish()
    {
        for (const auto& entry : obj_)
        {
            const auto key = entry.first.GetAsStringView();
            if (std::find(keys_begin_, keys_end_, key) == keys_end_)
            {
                Error(key, "is not defined by the configuration schema");
            }
        }
        for (const auto* it = keys_begin_; it != keys_end_; ++it)
        {
            if (std::find(requested_.begin(), requested_.end(), *it) == requested_.end())
            {
                Error(*it, "is declared in the schema table but is never read by the parser (internal error)");
            }
        }
    }

  private:
    /// Every read goes through here, so this also records that the key was requested.
    const score::json::Any* Find(std::string_view key)
    {
        requested_.push_back(key);
        const auto it = obj_.find(key);
        return it == obj_.end() ? nullptr : &it->second;
    }

    void Error(std::string_view key, const std::string& reason)
    {
        std::string name{scope_};
        name += scope_.empty() ? "" : ".";
        name += key;
        errors_.push_back("Config field '" + name + "' " + reason);
    }

    const JsonObject& obj_;
    std::string_view scope_;
    const std::string_view* keys_begin_;
    const std::string_view* keys_end_;
    std::vector<std::string>& errors_;
    std::vector<std::string_view> requested_;
};

/// Parse the optional "phc" nested object. If absent, @p cfg keeps defaults.
void ParsePhcConfig(JsonObjectReader& root, details::PhcConfig& cfg)
{
    auto reader = root.NestedReader(cs::kPhcKey, cs::kPhcKeys);
    if (!reader.has_value())
    {
        return;
    }
    reader->ReadBool(cs::kPhcEnabled, cfg.enabled);
    reader->ReadString(cs::kPhcDevice, cfg.device);
    reader->ReadInt(cs::kPhcStepThresholdNs, cfg.step_threshold_ns);
    reader->Finish();
}

/// Parse the optional "qnx" nested object. If absent, @p qnx keeps defaults.
void ParseQnxConfig(JsonObjectReader& root, TimeSlaveConfig::QnxSettings& qnx)
{
    auto reader = root.NestedReader(cs::kQnxKey, cs::kQnxKeys);
    if (!reader.has_value())
    {
        return;
    }
    reader->ReadString(cs::kQnxBpfDevicePath, qnx.bpf_device_path);
    reader->ReadBool(cs::kQnxSeeSent, qnx.see_sent);
    reader->Finish();
}

}  // namespace

// req-Id: comp_req__time_slave__configuration
ConfigParseResult ParseConfig(const std::string& path)
{
    ConfigParseResult result;

    // A directory or a missing path is not a config file: keep the built-in defaults rather than
    // failing. Invalid content is still rejected below.
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec))
    {
        score::mw::log::LogWarn(kTimeSlaveAppContext)
            << "Config path '" << path << "' is not a regular file, using built-in defaults";
        return result;
    }

    const score::json::JsonParser parser;
    const auto root_result = parser.FromFile(path);
    if (!root_result.has_value())
    {
        result.errors.push_back("Failed to parse config file '" + path +
                                "': " + std::string{root_result.error().Message()});
        return result;
    }

    const auto obj_result = root_result.value().As<JsonObject>();
    if (!obj_result.has_value())
    {
        result.errors.push_back("Config file '" + path + "' root is not a JSON object");
        return result;
    }

    auto& cfg = result.config;
    auto& opts = cfg.engine_opts;

    JsonObjectReader reader{obj_result.value().get(), "", cs::kRootKeys, result.errors};
    reader.ReadString(cs::kIfaceName, opts.iface_name);
    reader.ReadInt(cs::kDomainNumber, opts.domain_number);
    reader.ReadInt(cs::kPdelayReqIntervalMs, opts.pdelay_req_interval_ms);
    reader.ReadInt(cs::kPdelayWarmupMs, opts.pdelay_warmup_ms);
    reader.ReadInt(cs::kSyncTimeoutMs, opts.sync_timeout_ms);
    reader.ReadInt(cs::kFollowUpTimeoutMs, opts.follow_up_timeout_ms);
    reader.ReadInt(cs::kJumpFutureThresholdNs, opts.jump_future_threshold_ns);
    reader.ReadString(cs::kShmPath, cfg.shm_path);

    ParsePhcConfig(reader, opts.phc_config);
    ParseQnxConfig(reader, cfg.qnx);
    reader.Finish();

    if (!result.ok())
    {
        // Do not hand out a half-filled config: valid values read before an error was found
        // must not be mistaken for a usable configuration.
        result.config = TimeSlaveConfig{};
    }
    return result;
}

}  // namespace ts
}  // namespace score
