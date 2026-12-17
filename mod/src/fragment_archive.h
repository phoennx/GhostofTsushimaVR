#pragma once
// Read-only DSAR / PSARC / SMBS reader. Use one Archive on a single asset worker.
// Only the first compressed bytes of each file are needed to build the index.
// A mesh read verifies and expands each referenced page, including its last token.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <share.h>
#include <vector>

namespace part_assets {
struct Skin {
    int16_t joint[4];
    uint8_t weight[4];
};
struct Position { float x, y, z; };
struct Mesh {
    uint64_t key = 0;
    std::vector<uint16_t> indices;
    std::vector<Skin> vertices;
    // For packed XYZ apply the current draw's uniform scale and XYZ offset.
    // Float XYZ are already in local model units.
    std::vector<Position> positions;
    bool packed = false;
};

class Archive {
    using Byte = uint8_t;
    using Buffer = std::vector<Byte>;
    static constexpr uint32_t maxPage = 1024 * 1024;
    static constexpr uint32_t maxFile = 32 * 1024 * 1024;
    static constexpr uint32_t maxEntries = 131072;
    static constexpr uint32_t noPage = UINT32_MAX;

    struct Page {
        uint64_t start, disk;
        uint32_t raw, stored;
        Byte mode;
    };
    struct File { uint32_t page, size; };
    struct Record {
        uint64_t key, start;
        uint32_t indices, vertices, skin;
        uint8_t stride;
    };

    std::FILE* file_ = nullptr;
    uint64_t length_ = 0;
    std::vector<Page> pages_;
    std::vector<File> files_;
    std::vector<Record> records_;
    Buffer compressed_, page_, payload_;
    uint32_t cached_ = noPage;
    bool ready_ = false;

    // DSAR and SMBS use little endian on PC, PSARC uses big endian.
    template<class T> static T get(const Byte* p) {
        T t;
        std::memcpy(&t, p, sizeof t);
        return t;
    }
    static uint32_t le(const Byte* p) { return get<uint32_t>(p); }
    static uint64_t be(const Byte* p, unsigned bytes = 4) {
        uint64_t v = 0;
        while (bytes--) v = (v << 8) | *p++;
        return v;
    }
    bool fetch(uint64_t pos, size_t n, Buffer& out) {
        if (!file_ || !n || pos > length_ || n > length_ - pos) return false;
        out.resize(n);
        return _fseeki64(file_, static_cast<int64_t>(pos), SEEK_SET) == 0 &&
               std::fread(out.data(), 1, n, file_) == n;
    }
    static bool runLength(const Buffer& src, size_t& p, size_t& count) {
        if (count != 15) return true;
        unsigned add;
        do {
            if (p >= src.size()) return false;
            add = src[p++];
            count += add;
            if (count > maxPage) return false;
        } while (add == 255);
        return true;
    }
    // LZ4 raw blocks use a 16-bit backward distance and can overlap themselves.
    // Prefix decoding stops once 'want' bytes are available. Full decoding must
    // consume exactly the advertised input and finish with a literal sequence.
    static bool expand(const Buffer& src, size_t raw, Buffer& dst, size_t want) {
        if (!want || want > raw || raw > maxPage) return false;
        const bool partial = want != raw;
        dst.resize(want);
        size_t p = 0, n = 0;
        while (p < src.size()) {
            const unsigned token = src[p++];
            size_t literals = token >> 4;
            if (!runLength(src, p, literals) || literals > raw - n) return false;
            const size_t take = (std::min)(literals, want - n);
            if (take > src.size() - p) return false;
            if (take) std::memcpy(dst.data() + n, src.data() + p, take);
            n += take;
            p += take;
            if (partial && n == want) return true;
            if (p == src.size()) return n == raw && (token & 15) == 0;
            if (n == raw || src.size() - p < 2) return false;
            const size_t distance = get<uint16_t>(src.data() + p);
            p += 2;
            if (!distance || distance > n) return false;
            size_t match = token & 15;
            if (!runLength(src, p, match)) return false;
            match += 4;
            if (match > raw - n) return false;
            size_t left = (std::min)(match, want - n);
            // Copy a disjoint seed, then double the available repeated pattern.
            size_t step = distance;
            while (left) {
                const size_t size = (std::min)(step, left);
                std::memcpy(dst.data() + n, dst.data() + n - step, size);
                n += size;
                left -= size;
                step += size;
            }
            if (partial && n == want) return true;
        }
        return false;
    }
    bool load(uint32_t index) {
        if (index == cached_ && cached_ != noPage) return true;
        if (index >= pages_.size()) return false;
        const Page& q = pages_[index];
        cached_ = noPage;
        if (q.mode == 0) {
            if (!fetch(q.disk, q.raw, page_)) return false;
        } else if (q.mode != 3 || !fetch(q.disk, q.stored, compressed_) ||
                   !expand(compressed_, q.raw, page_, q.raw)) return false;
        cached_ = index;
        return true;
    }
    bool readPayload(uint64_t start, size_t size) {
        auto it = std::upper_bound(pages_.begin(), pages_.end(), start,
            [](uint64_t a, const Page& b) { return a < b.start; });
        if (it == pages_.begin() || !size || size > maxFile) return false;
        uint32_t i = static_cast<uint32_t>(it - pages_.begin() - 1);
        payload_.resize(size);
        size_t done = 0;
        while (done < size) {
            if (!load(i)) return false;
            const uint64_t offset = start + done - pages_[i].start;
            if (offset >= page_.size()) return false;
            const size_t n = (std::min)(size - done, page_.size() - size_t(offset));
            std::memcpy(payload_.data() + done, page_.data() + offset, n);
            done += n;
            ++i;
        }
        return true;
    }

    bool directory() {
        Buffer head, entries;
        if (!fetch(0, 32, head) || std::memcmp(head.data(), "DSAR", 4) ||
            le(head.data() + 4) != 0x10003) return false;
        const uint32_t count = le(head.data() + 8);
        const uint64_t logical = get<uint64_t>(head.data() + 16);
        if (!count || count > 65536 || le(head.data() + 12) != 32 + count * 32 ||
            !fetch(32, count * 32, entries)) return false;
        pages_.reserve(count);
        uint64_t virtualEnd = 0, diskEnd = 32 + count * 32;
        for (uint32_t i = 0; i < count; ++i) {
            const Byte* b = entries.data() + i * 32;
            const Page q{get<uint64_t>(b), get<uint64_t>(b + 8), le(b + 16), le(b + 20), b[24]};
            if (q.start != virtualEnd || !q.raw || q.raw > maxPage ||
                q.disk < diskEnd || q.disk > length_ || q.stored > length_ - q.disk ||
                q.stored > maxPage + maxPage / 255 + 32) return false;
            if (q.mode == 0 ? q.stored != q.raw :
                q.mode == 3 ? !q.stored : q.mode != 254 || q.stored) return false;
            virtualEnd += q.raw;
            diskEnd = q.disk + q.stored;
            pages_.push_back(q);
        }
        if (virtualEnd != logical || !load(0) || page_.size() < 62) return false;
        const Byte* t = page_.data();
        if (std::memcmp(t, "PSAR", 4) || be(t + 4) != 0x10004 ||
            std::memcmp(t + 8, "zlib", 4) || be(t + 12) != page_.size() ||
            be(t + 16) != 30 || be(t + 24) != 65536 || be(t + 28) != 14) return false;
        const size_t total = size_t(be(t + 20));
        if (total < 2 || total > 8192 || total * 30 > page_.size() - 32) return false;
        const size_t blockBytes = page_.size() - 32 - total * 30;
        if (blockBytes & 1) return false;
        files_.reserve(total);
        for (size_t i = 0; i < total; ++i) {
            const Byte* b = t + 32 + 30 * i;
            if (i && std::memcmp(b - 30, b, 16) >= 0) return false;
            const uint64_t offset = be(b + 25, 5), bytes = be(b + 20, 5);
            if (!bytes || bytes > maxFile || offset >= logical || bytes > logical - offset ||
                be(b + 16) + ((bytes + 65535) >> 16) > blockBytes / 2) return false;
            const auto it = std::lower_bound(pages_.begin(), pages_.end(), offset,
                [](const Page& page, uint64_t at) { return page.start < at; });
            if (it == pages_.end() || it->start != offset || it->mode == 254) return false;
            if (!i && (it != pages_.begin() + 1 || get<uint64_t>(b) || get<uint64_t>(b + 8)))
                return false;
            files_.push_back({uint32_t(it - pages_.begin()), uint32_t(bytes)});
        }
        std::sort(files_.begin(), files_.end(), [](File a, File b) { return a.page < b.page; });
        // The first PSARC entry is the name list. All remaining files begin and
        // end on page boundaries with optional zero-fill pages between files.
        size_t next = 1;
        for (const auto& f : files_) {
            while (next < pages_.size() && pages_[next].mode == 254) ++next;
            if (next != f.page) return false;
            size_t remain = f.size;
            while (remain) {
                if (next >= pages_.size() || pages_[next].mode == 254 ||
                    pages_[next].raw > remain) return false;
                remain -= pages_[next++].raw;
            }
        }
        return next == pages_.size();
    }

    bool header(const File& f) {
        const Page& q = pages_[f.page];
        if (q.raw < 44) return false;
        if (q.mode == 3) {
            if (!fetch(q.disk, (std::min)(q.stored, 1024u), compressed_) ||
                !expand(compressed_, q.raw, payload_, 44)) return false;
        } else if (!fetch(q.disk, 44, payload_)) return false;
        const Byte* p = payload_.data();
        if (std::memcmp(p, "SMBS", 4) || le(p + 4) != 0x10001 || le(p + 28) ||
            le(p + 36) != 0xbadbad13) return false;
        const uint32_t size = le(p + 24);
        if (size < 44 || size > 65536 || size > q.raw || size >= f.size ||
            le(p + 32) != f.size - size) return false;
        if (q.mode == 0) return fetch(q.disk, size, payload_);
        if (expand(compressed_, q.raw, payload_, size)) return true;
        // A literal sequence can add one length extension byte per 255 bytes.
        const uint32_t limit = (std::min)(q.stored, size + size / 255 + 64);
        return limit > compressed_.size() && fetch(q.disk, limit, compressed_) &&
               expand(compressed_, q.raw, payload_, size);
    }
    static Record describe(uint64_t key, uint64_t base, uint32_t* s, unsigned count) {
        Record r{key, base + s[0], 0, 0, 0, 0};
        const uint32_t indexBytes = s[1] - s[0], width = s[2] - s[1];
        if (count < 6 || !indexBytes || indexBytes % 6 == 4 ||
            (width != 6 && width != 12)) return r;
        // Some facial draws interleave the positions with other attributes.
        const bool interleaved = s[3] - s[2] == width / 3;
        const uint32_t stride = interleaved ? (width == 6 ? 20 : 28) : (width == 6 ? 8 : 16);
        const uint32_t span = s[interleaved ? 6 : 3] - s[1];
        const uint32_t vertices = span / stride;
        if (span % stride || vertices < 3 || vertices > 65536 ||
            indexBytes / 6 > 262144 || indexBytes % 4) return r;
        // Joint/weight streams are adjacent. With blend shapes, four trailing
        // metadata streams follow them, including overlapping morph data.
        const unsigned skin = count == 16 ? 11 : count - 1;
        if (skin < (interleaved ? 6u : 3u) ||
            s[skin + 1] - s[skin] != vertices * 8 ||
            s[skin + 2] - s[skin + 1] != vertices * 4) return r;
        r.indices = (indexBytes / 6) * 3;
        r.vertices = vertices;
        r.skin = s[skin] - s[0];
        r.stride = uint8_t(stride);
        return r;
    }
    bool indexFile(const File& f) {
        if (!header(f)) return false;
        const Byte* b = payload_.data();
        const size_t size = payload_.size();
        const uint32_t entries = le(b + 40), dataSize = le(b + 32);
        if (!entries || entries > 1024 || entries > maxEntries - records_.size()) return false;
        size_t cursor = 44;
        uint32_t previous = 0;
        for (uint32_t i = 0; i < entries; ++i) {
            if (size - cursor < 15) return false;
            const Byte* row = b + cursor;
            const uint64_t key = get<uint64_t>(row);
            const unsigned count = row[14];
            if (!key || row[12] >= row[13] || count < 4 || count > 16 ||
                count * 4 > size - cursor - 15) return false;
            cursor += 15 + 4 * count;
            if (size - cursor < 12) return false;
            uint32_t s[18]{};
            s[0] = le(row + 8);
            s[count + 1] = i + 1 == entries ? dataSize : le(b + cursor + 8);
            if ((i ? s[0] <= previous : s[0] != 0) || s[0] % 4 ||
                s[count + 1] <= s[0] || s[count + 1] > dataSize) return false;
            for (unsigned j = 1; j <= count; ++j) {
                s[j] = le(row + 15 + 4 * (j - 1));
                // A morph marker can point back into the preceding auxiliary
                // stream. Keep even that marker inside its own draw.
                const unsigned prior = count == 16 && j == 15 ? 13 : j - 1;
                if (s[j] < s[prior] || s[j] > s[count + 1]) return false;
            }
            records_.push_back(describe(key, pages_[f.page].start + size, s, count));
            previous = s[0];
        }
        if (size - cursor < 8 || le(b + cursor) != 0xbadbad13) return false;
        const uint32_t levels = le(b + cursor + 4);
        if (!levels || levels > 32 || 8 + levels * 5 != size - cursor) return false;
        for (uint32_t i = 0; i < levels; ++i) {
            const uint32_t at = le(b + cursor + 9 + i * 5);
            if (at >= dataSize || at % 4) return false;
        }
        return true;
    }
    static float coordinate(const Byte* p, bool packed) {
        if (!packed) return get<float>(p);
        const int16_t q = get<int16_t>(p);
        return q == INT16_MIN ? -1.f : float(q) / 32767.f;
    }
    bool decode(const Record& r, Mesh& out) {
        if (!r.vertices || !r.indices || !readPayload(r.start, r.skin + 12u * r.vertices))
            return false;
        const Byte* b = payload_.data();
        const Byte* pos = b + ((r.indices * 2 + 3) & ~3u);
        const Byte* joints = b + r.skin;
        const Byte* weights = joints + 8 * r.vertices;
        out.indices.resize(r.indices);
        std::memcpy(out.indices.data(), b, 2 * r.indices);
        for (uint16_t index : out.indices) if (index >= r.vertices) return false;
        out.packed = r.stride == 8 || r.stride == 20;
        const unsigned step = out.packed ? 2 : 4;
        out.vertices.resize(r.vertices);
        out.positions.resize(r.vertices);
        for (uint32_t i = 0; i < r.vertices; ++i) {
            const Byte* p = pos + r.stride * i;
            Position v{coordinate(p, out.packed), coordinate(p + step, out.packed),
                       coordinate(p + 2 * step, out.packed)};
            if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z)) return false;
            out.positions[i] = v;
            Skin& skin = out.vertices[i];
            std::memcpy(skin.joint, joints + 8 * i, 8);
            const Byte* w = weights + 4 * i;
            const unsigned sum = w[0] + w[1] + w[2];
            if (sum > 255 || w[3] || skin.joint[0] == -1) return false;
            skin.weight[0] = uint8_t(255 - sum);
            for (unsigned j = 1; j < 4; ++j) skin.weight[j] = w[j - 1];
            for (unsigned j = 0; j < 4; ++j) {
                const int index = skin.joint[j];
                // -1 is unused, smaller values select simulated particle rows.
                if (index < -4097 || index >= 4096 || (index == -1 && skin.weight[j])) return false;
            }
        }
        out.key = r.key;
        return true;
    }
    static void clear(Mesh& out) {
        out.key = 0;
        out.packed = false;
        out.indices.clear();
        out.vertices.clear();
        out.positions.clear();
    }

public:
    Archive() = default;
    Archive(const Archive&) = delete;
    Archive& operator=(const Archive&) = delete;
    ~Archive() { close(); }

    void close() {
        if (file_) std::fclose(file_);
        file_ = nullptr;
        ready_ = false;
        cached_ = noPage;
        length_ = 0;
        pages_.clear();
        files_.clear();
        records_.clear();
    }
    bool open(const wchar_t* path) {
        close();
        if (!path || !*path) return false;
        file_ = _wfsopen(path, L"rb", _SH_DENYNO);
        if (!file_) return false;
        std::setvbuf(file_, nullptr, _IONBF, 0);
        if (!_fseeki64(file_, 0, SEEK_END)) {
            const auto end = _ftelli64(file_);
            if (end > 0) {
                length_ = uint64_t(end);
                if (directory()) return true;
            }
        }
        close();
        return false;
    }
    // Run once off the frame thread. A failed prepare invalidates the archive.
    bool prepare() {
        if (ready_) return true;
        if (!file_) return false;
        records_.reserve((std::min)(size_t(maxEntries), files_.size() * 16));
        for (size_t i = 1; i < files_.size(); ++i) {
            if (!indexFile(files_[i])) { close(); return false; }
        }
        std::sort(records_.begin(), records_.end(), [](const Record& a, const Record& b) {
            return a.key < b.key;
        });
        for (size_t i = 1; i < records_.size(); ++i) {
            if (records_[i - 1].key == records_[i].key) { close(); return false; }
        }
        ready_ = true;
        return true;
    }
    // Failure never leaves an earlier actor's mesh in result.
    bool read(uint64_t key, Mesh& result) {
        clear(result);
        if (!key || !prepare()) return false;
        const auto it = std::lower_bound(records_.begin(), records_.end(), key,
            [](const Record& r, uint64_t k) { return r.key < k; });
        if (it == records_.end() || it->key != key) return false;
        if (decode(*it, result)) return true;
        clear(result);
        return false;
    }
};
} // namespace part_assets
