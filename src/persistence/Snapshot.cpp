#include "persistence/Snapshot.hpp"

#include <cstdio>
#include <cstring>
#include <fstream>

namespace redis::snapshot {

namespace {

const std::string kMagic = "MINIREDIS";
constexpr uint8_t kVersion = 1;
constexpr uint8_t kEndOfFile = 0xFF;

// ---- Writing -------------------------------------------------------------------

class Writer {
public:
    explicit Writer(std::ofstream& out) : out_(out) {}

    void u8(uint8_t value) { out_.put(static_cast<char>(value)); }

    void u64(uint64_t value) {
        for (int i = 0; i < 8; ++i) {
            u8(static_cast<uint8_t>(value >> (8 * i)));
        }
    }

    void str(const std::string& text) {
        u64(text.size());
        out_.write(text.data(), static_cast<std::streamsize>(text.size()));
    }

    void f64(double value) {
        uint64_t bits = 0;
        std::memcpy(&bits, &value, sizeof(bits));  // store the exact IEEE-754 bits
        u64(bits);
    }

    // Lists and sets: a count followed by each element.
    template <typename Container>
    void strings(const Container& items) {
        u64(items.size());
        for (const auto& item : items) str(item);
    }

private:
    std::ofstream& out_;
};

void writeValue(Writer& writer, const Value& value) {
    if (const auto* text = std::get_if<StringValue>(&value)) {
        writer.str(*text);
    } else if (const auto* list = std::get_if<ListValue>(&value)) {
        writer.strings(*list);
    } else if (const auto* set = std::get_if<SetValue>(&value)) {
        writer.strings(*set);
    } else if (const auto* hash = std::get_if<HashValue>(&value)) {
        writer.u64(hash->size());
        for (const auto& [field, fieldValue] : *hash) {
            writer.str(field);
            writer.str(fieldValue);
        }
    } else if (const auto* zset = std::get_if<ZSetValue>(&value)) {
        writer.u64(zset->size());
        for (const auto& [score, member] : *zset) {
            writer.str(member);
            writer.f64(score);
        }
    }
}

// ---- Reading -------------------------------------------------------------------

// Any read failure (truncated or corrupt file) throws, and load() catches it.
struct CorruptFile {};

class Reader {
public:
    explicit Reader(std::ifstream& in) : in_(in) {}

    uint8_t u8() {
        const int c = in_.get();
        if (c == EOF) throw CorruptFile{};
        return static_cast<uint8_t>(c);
    }

    uint64_t u64() {
        uint64_t value = 0;
        for (int i = 0; i < 8; ++i) {
            value |= static_cast<uint64_t>(u8()) << (8 * i);
        }
        return value;
    }

    double f64() {
        const uint64_t bits = u64();
        double value = 0;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    std::string str() {
        const uint64_t length = u64();
        std::string text;
        // Read in chunks so a corrupt huge length can't allocate gigabytes up front.
        constexpr uint64_t kChunk = 64 * 1024;
        for (uint64_t remaining = length; remaining > 0;) {
            const uint64_t take = remaining < kChunk ? remaining : kChunk;
            const size_t oldSize = text.size();
            text.resize(oldSize + take);
            in_.read(&text[oldSize], static_cast<std::streamsize>(take));
            if (static_cast<uint64_t>(in_.gcount()) != take) throw CorruptFile{};
            remaining -= take;
        }
        return text;
    }

private:
    std::ifstream& in_;
};

Value readValue(Reader& reader, uint8_t type) {
    switch (type) {
        case 0:
            return reader.str();
        case 1: {
            ListValue list;
            for (uint64_t n = reader.u64(); n > 0; --n) list.push_back(reader.str());
            return list;
        }
        case 2: {
            HashValue hash;
            for (uint64_t n = reader.u64(); n > 0; --n) {
                std::string field = reader.str();
                hash[std::move(field)] = reader.str();
            }
            return hash;
        }
        case 3: {
            SetValue set;
            for (uint64_t n = reader.u64(); n > 0; --n) set.insert(reader.str());
            return set;
        }
        case 4: {
            ZSetValue zset;
            for (uint64_t n = reader.u64(); n > 0; --n) {
                std::string member = reader.str();
                zset.add(member, reader.f64());
            }
            return zset;
        }
    }
    throw CorruptFile{};
}

}  // namespace

bool save(Database& db, const std::string& path) {
    const std::string tempPath = path + ".tmp";
    {
        std::ofstream out(tempPath, std::ios::binary | std::ios::trunc);
        if (!out) {
            return false;
        }
        Writer writer(out);

        out.write(kMagic.data(), static_cast<std::streamsize>(kMagic.size()));
        writer.u8(kVersion);

        db.forEach([&](const std::string& key, const Value& value,
                       std::optional<TimestampMs> expiresAt) {
            writer.u8(static_cast<uint8_t>(value.index()));
            writer.u8(expiresAt ? 1 : 0);
            if (expiresAt) writer.u64(static_cast<uint64_t>(*expiresAt));
            writer.str(key);
            writeValue(writer, value);
        });

        writer.u8(kEndOfFile);
        out.flush();
        if (!out) {
            std::remove(tempPath.c_str());
            return false;
        }
    }
    return std::rename(tempPath.c_str(), path.c_str()) == 0;
}

bool load(Database& db, const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return false;
    }

    db.clear();
    Reader reader(in);
    try {
        std::string magic(kMagic.size(), '\0');
        in.read(&magic[0], static_cast<std::streamsize>(magic.size()));
        if (magic != kMagic || reader.u8() != kVersion) {
            return false;
        }

        while (true) {
            const uint8_t type = reader.u8();
            if (type == kEndOfFile) {
                return true;
            }
            const bool hasExpiry = reader.u8() == 1;
            const auto expiresAt = hasExpiry ? std::optional<TimestampMs>(
                                                   static_cast<TimestampMs>(reader.u64()))
                                             : std::nullopt;
            std::string key = reader.str();
            Value value = readValue(reader, type);

            // Keys that expired while the server was down are simply skipped.
            if (expiresAt && *expiresAt <= db.now()) {
                continue;
            }
            db.set(key, std::move(value));
            if (expiresAt) db.setExpiry(key, *expiresAt);
        }
    } catch (const CorruptFile&) {
        db.clear();
        return false;
    }
}

}  // namespace redis::snapshot
