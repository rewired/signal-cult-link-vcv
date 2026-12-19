#pragma once
#include "engine.hpp"

namespace signalBatch {
// A batch starts with the big-endian record count. Each record contains
// a 16-byte bank ID, jack index, type, voice count and one 32-bit word per voice.
constexpr size_t recordHeader = 19;
constexpr size_t maxRecords = Engine::maxSendsPerArtist * lanes;
static_assert(2 + maxRecords * (recordHeader + maxVoices * 4) <= crypto::maxFramePayload);

// Validate every record before making any changes visible to the audio thread.
inline bool valid(const std::vector<uint8_t>& payload) {
    if (payload.size() < 2)
        return false;
    size_t count = (size_t(payload[0]) << 8) | payload[1];
    if (!count || count > maxRecords)
        return false;
    size_t off = 2;
    for (size_t idx = 0; idx < count; ++idx) {
        if (off + recordHeader > payload.size())
            return false;
        const auto* rec = payload.data() + off;
        if (rec[16] >= lanes || rec[17] > Pitch || rec[18] > maxVoices)
            return false;
        off += recordHeader + 4 * rec[18];
    }
    return off == payload.size();
}
} // namespace signalBatch
