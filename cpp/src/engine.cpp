#include "epoch/engine.h"

#include <algorithm>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <sstream>

namespace epoch {

namespace {
constexpr std::uint64_t kFnvOffsetBasis = 0xcbf29ce484222325ULL;
constexpr std::uint64_t kFnvPrime = 0x100000001b3ULL;

// Accumulate into the signed int64 domain with two's-complement wrap. The protocol pins
// the state domain to int64, so a payload that crosses the boundary must wrap rather than
// leave the domain: unsigned arithmetic is always modular, and the bit pattern is decoded
// back to a signed value without an out-of-range conversion (implementation-defined here).
std::int64_t add_wrapped(std::int64_t state, std::int64_t payload)
{
    constexpr std::uint64_t kInt64MinBits = 0x8000000000000000ULL;
    const std::uint64_t sum = static_cast<std::uint64_t>(state) + static_cast<std::uint64_t>(payload);
    if (sum < kInt64MinBits)
    {
        return static_cast<std::int64_t>(sum);
    }
    const std::uint64_t magnitude = (~sum + 1ULL) & 0xFFFFFFFFFFFFFFFFULL;
    if (magnitude == kInt64MinBits)
    {
        return std::numeric_limits<std::int64_t>::min();
    }
    return -static_cast<std::int64_t>(magnitude);
}

} // namespace

std::string fnv1a64_hex(const std::string &input)
{
    std::uint64_t hash = kFnvOffsetBasis;
    for (unsigned char byte : input)
    {
        hash ^= static_cast<std::uint64_t>(byte);
        hash *= kFnvPrime;
    }

    std::ostringstream out;
    out << std::hex << std::nouppercase << std::setw(16) << std::setfill('0') << hash;
    return out.str();
}

std::vector<EpochResult> process_messages(std::vector<Message> messages)
{
    std::sort(messages.begin(), messages.end(), [](const Message &a, const Message &b) {
        if (a.epoch != b.epoch)
        {
            return a.epoch < b.epoch;
        }
        if (a.channel_id != b.channel_id)
        {
            return a.channel_id < b.channel_id;
        }
        if (a.qos != b.qos)
        {
            return a.qos > b.qos;
        }
        if (a.source_id != b.source_id)
        {
            return a.source_id < b.source_id;
        }
        return a.source_seq < b.source_seq;
    });

    std::vector<EpochResult> results;
    std::int64_t current_epoch = 0;
    std::int64_t state = 0;
    bool has_epoch = false;

    for (const auto &msg : messages)
    {
        if (!has_epoch)
        {
            current_epoch = msg.epoch;
            has_epoch = true;
        }
        if (msg.epoch != current_epoch)
        {
            std::string hash = fnv1a64_hex("state:" + std::to_string(state));
            results.push_back({current_epoch, state, hash});
            current_epoch = msg.epoch;
        }
        state = add_wrapped(state, msg.payload);
    }

    if (has_epoch)
    {
        std::string hash = fnv1a64_hex("state:" + std::to_string(state));
        results.push_back({current_epoch, state, hash});
    }

    return results;
}

} // namespace epoch
