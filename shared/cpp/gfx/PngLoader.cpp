#include "PngLoader.hpp"

#include <algorithm>
#include <array>
#include <cstring>

namespace axolotl {
namespace {

struct BitStream {
    const uint8_t* data = nullptr;
    size_t size = 0;
    size_t bytePos = 0;
    uint32_t bitBuf = 0;
    int bitCount = 0;

    void ensureBits(int n) {
        while (bitCount < n && bytePos < size) {
            bitBuf |= static_cast<uint32_t>(data[bytePos++]) << bitCount;
            bitCount += 8;
        }
    }

    bool readBits(int n, uint32_t& out) {
        ensureBits(n);
        if (bitCount < n) return false;
        out = bitBuf & ((1u << n) - 1u);
        bitBuf >>= n;
        bitCount -= n;
        return true;
    }

    void alignToByte() {
        int drop = bitCount & 7;
        bitBuf >>= drop;
        bitCount -= drop;
    }

    bool readAlignedBytes(uint8_t* dst, size_t count) {
        alignToByte();
        while (count > 0 && bitCount >= 8) {
            *dst++ = static_cast<uint8_t>(bitBuf & 0xFFu);
            bitBuf >>= 8;
            bitCount -= 8;
            --count;
        }
        if (bytePos + count > size) return false;
        if (count > 0) {
            std::memcpy(dst, data + bytePos, count);
            bytePos += count;
        }
        return true;
    }
};

struct HuffTree {
    static constexpr int kMaxBits = 15;
    static constexpr int kMaxSyms = 320;
    int counts[kMaxBits + 1]{};
    int symbols[kMaxSyms]{};
    int maxCode[kMaxBits + 1]{};
    int firstSymbol[kMaxBits + 1]{};
    int firstCode[kMaxBits + 1]{};

    bool build(const int* lengths, int numSyms) {
        if (numSyms > kMaxSyms) return false;
        std::memset(counts, 0, sizeof(counts));
        for (int i = 0; i < numSyms; ++i) {
            if (lengths[i] < 0 || lengths[i] > kMaxBits) return false;
            counts[lengths[i]]++;
        }
        counts[0] = 0;

        int offsets[kMaxBits + 1]{};
        int code = 0;
        int symOff = 0;
        for (int len = 1; len <= kMaxBits; ++len) {
            offsets[len] = symOff;
            firstSymbol[len] = symOff;
            firstCode[len] = code;
            symOff += counts[len];
            maxCode[len] = (counts[len] > 0) ? (code + counts[len] - 1) : -1;
            code = (code + counts[len]) << 1;
        }

        for (int s = 0; s < numSyms; ++s) {
            int l = lengths[s];
            if (l > 0) {
                symbols[offsets[l]++] = s;
            }
        }
        return true;
    }

    bool decode(BitStream& bs, int& outSym) const {
        int code = 0;
        for (int len = 1; len <= kMaxBits; ++len) {
            uint32_t b = 0;
            if (!bs.readBits(1, b)) return false;
            code = (code << 1) | static_cast<int>(b);
            if (counts[len] > 0 && code <= maxCode[len]) {
                int idx = firstSymbol[len] + (code - firstCode[len]);
                outSym = symbols[idx];
                return true;
            }
        }
        return false;
    }
};

bool inflateZlib(const uint8_t* src, size_t srcLen, std::vector<uint8_t>& out) {
    if (srcLen < 6) return false;
    uint8_t cmf = src[0];
    uint8_t flg = src[1];
    if ((cmf & 0x0F) != 8) return false;
    if (((static_cast<uint16_t>(cmf) << 8) | flg) % 31 != 0) return false;
    size_t start = 2;
    if (flg & 0x20) start += 4;
    if (start >= srcLen) return false;

    BitStream bs;
    bs.data = src + start;
    bs.size = srcLen - start;

    static const int kLenBase[29] = {
        3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
        35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
    };
    static const int kLenExtra[29] = {
        0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
        3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
    };
    static const int kDistBase[30] = {
        1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
        257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577
    };
    static const int kDistExtra[30] = {
        0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
        7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
    };
    static const int kCodeOrder[19] = {
        16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
    };

    uint32_t bfinal = 0;
    do {
        uint32_t btype = 0;
        if (!bs.readBits(1, bfinal) || !bs.readBits(2, btype)) return false;
        if (btype == 0) {
            uint8_t hdr[4];
            if (!bs.readAlignedBytes(hdr, 4)) return false;
            uint16_t len = static_cast<uint16_t>(hdr[0]) | (static_cast<uint16_t>(hdr[1]) << 8);
            uint16_t nlen = static_cast<uint16_t>(hdr[2]) | (static_cast<uint16_t>(hdr[3]) << 8);
            if ((len ^ 0xFFFFu) != nlen) return false;
            size_t oldSz = out.size();
            out.resize(oldSz + len);
            if (!bs.readAlignedBytes(out.data() + oldSz, len)) return false;
        } else if (btype == 1 || btype == 2) {
            HuffTree litTree, distTree;
            if (btype == 1) {
                int litLens[288];
                for (int i = 0; i <= 143; ++i) litLens[i] = 8;
                for (int i = 144; i <= 255; ++i) litLens[i] = 9;
                for (int i = 256; i <= 279; ++i) litLens[i] = 7;
                for (int i = 280; i <= 287; ++i) litLens[i] = 8;
                int distLens[32];
                for (int i = 0; i < 32; ++i) distLens[i] = 5;
                if (!litTree.build(litLens, 288) || !distTree.build(distLens, 32)) return false;
            } else {
                uint32_t hlit = 0, hdist = 0, hclen = 0;
                if (!bs.readBits(5, hlit) || !bs.readBits(5, hdist) || !bs.readBits(4, hclen)) return false;
                int nLit = static_cast<int>(hlit) + 257;
                int nDist = static_cast<int>(hdist) + 1;
                int nCode = static_cast<int>(hclen) + 4;
                if (nLit > 286 || nDist > 30) return false;

                int codeLens[19]{};
                for (int i = 0; i < nCode; ++i) {
                    uint32_t v = 0;
                    if (!bs.readBits(3, v)) return false;
                    codeLens[kCodeOrder[i]] = static_cast<int>(v);
                }
                HuffTree codeTree;
                if (!codeTree.build(codeLens, 19)) return false;

                int allLens[320]{};
                int total = nLit + nDist;
                int idx = 0;
                while (idx < total) {
                    int sym = 0;
                    if (!codeTree.decode(bs, sym)) return false;
                    if (sym < 16) {
                        allLens[idx++] = sym;
                    } else {
                        int rep = 0;
                        int val = 0;
                        uint32_t extra = 0;
                        if (sym == 16) {
                            if (idx == 0 || !bs.readBits(2, extra)) return false;
                            val = allLens[idx - 1];
                            rep = 3 + static_cast<int>(extra);
                        } else if (sym == 17) {
                            if (!bs.readBits(3, extra)) return false;
                            rep = 3 + static_cast<int>(extra);
                        } else {
                            if (!bs.readBits(7, extra)) return false;
                            rep = 11 + static_cast<int>(extra);
                        }
                        if (idx + rep > total) return false;
                        for (int r = 0; r < rep; ++r) allLens[idx++] = val;
                    }
                }
                if (!litTree.build(allLens, nLit) || !distTree.build(allLens + nLit, nDist)) return false;
            }

            while (true) {
                int sym = 0;
                if (!litTree.decode(bs, sym)) return false;
                if (sym < 256) {
                    out.push_back(static_cast<uint8_t>(sym));
                } else if (sym == 256) {
                    break;
                } else {
                    int lIdx = sym - 257;
                    if (lIdx < 0 || lIdx >= 29) return false;
                    uint32_t extra = 0;
                    if (kLenExtra[lIdx] > 0 && !bs.readBits(kLenExtra[lIdx], extra)) return false;
                    int matchLen = kLenBase[lIdx] + static_cast<int>(extra);

                    int dSym = 0;
                    if (!distTree.decode(bs, dSym) || dSym < 0 || dSym >= 30) return false;
                    uint32_t dExtra = 0;
                    if (kDistExtra[dSym] > 0 && !bs.readBits(kDistExtra[dSym], dExtra)) return false;
                    int dist = kDistBase[dSym] + static_cast<int>(dExtra);
                    if (dist <= 0 || static_cast<size_t>(dist) > out.size()) return false;

                    for (int k = 0; k < matchLen; ++k) {
                        out.push_back(out[out.size() - static_cast<size_t>(dist)]);
                    }
                }
            }
        } else {
            return false;
        }
    } while (bfinal == 0);

    return true;
}

inline uint32_t readU32BE(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) |
           (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) |
           static_cast<uint32_t>(p[3]);
}

inline uint8_t paethPredictor(uint8_t a, uint8_t b, uint8_t c) {
    int p = static_cast<int>(a) + static_cast<int>(b) - static_cast<int>(c);
    int pa = std::abs(p - static_cast<int>(a));
    int pb = std::abs(p - static_cast<int>(b));
    int pc = std::abs(p - static_cast<int>(c));
    if (pa <= pb && pa <= pc) return a;
    if (pb <= pc) return b;
    return c;
}

}  // namespace

bool decodePngFromMemory(const uint8_t* data, size_t size, PngImage& outImage) {
    if (!data || size < 33) return false;
    static const uint8_t kSig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    if (std::memcmp(data, kSig, 8) != 0) return false;

    uint32_t w = 0, h = 0;
    uint8_t bitDepth = 0, colorType = 0, comp = 0, filt = 0, interlace = 0;
    std::vector<uint8_t> idat;
    std::vector<uint8_t> plte;
    std::vector<uint8_t> trns;

    size_t pos = 8;
    while (pos + 12 <= size) {
        uint32_t chunkLen = readU32BE(data + pos);
        const uint8_t* ctype = data + pos + 4;
        if (pos + 12 + chunkLen > size) return false;
        const uint8_t* chunkData = data + pos + 8;

        if (std::memcmp(ctype, "IHDR", 4) == 0 && chunkLen >= 13) {
            w = readU32BE(chunkData);
            h = readU32BE(chunkData + 4);
            bitDepth = chunkData[8];
            colorType = chunkData[9];
            comp = chunkData[10];
            filt = chunkData[11];
            interlace = chunkData[12];
        } else if (std::memcmp(ctype, "PLTE", 4) == 0) {
            plte.assign(chunkData, chunkData + chunkLen);
        } else if (std::memcmp(ctype, "tRNS", 4) == 0) {
            trns.assign(chunkData, chunkData + chunkLen);
        } else if (std::memcmp(ctype, "IDAT", 4) == 0) {
            idat.insert(idat.end(), chunkData, chunkData + chunkLen);
        } else if (std::memcmp(ctype, "IEND", 4) == 0) {
            break;
        }
        pos += 12 + chunkLen;
    }

    if (w == 0 || h == 0 || bitDepth != 8 || comp != 0 || filt != 0 || interlace != 0) {
        return false;
    }

    int bpp = 0;
    switch (colorType) {
        case 0: bpp = 1; break;
        case 2: bpp = 3; break;
        case 3: bpp = 1; break;
        case 4: bpp = 2; break;
        case 6: bpp = 4; break;
        default: return false;
    }

    std::vector<uint8_t> raw;
    if (!inflateZlib(idat.data(), idat.size(), raw)) return false;

    const size_t stride = static_cast<size_t>(w) * static_cast<size_t>(bpp);
    if (raw.size() < static_cast<size_t>(h) * (stride + 1)) return false;

    std::vector<uint8_t> recon(static_cast<size_t>(h) * stride);
    size_t inPos = 0;
    for (uint32_t y = 0; y < h; ++y) {
        uint8_t ftype = raw[inPos++];
        size_t rowStart = static_cast<size_t>(y) * stride;
        size_t prevStart = (y > 0) ? (static_cast<size_t>(y - 1) * stride) : 0;
        for (size_t x = 0; x < stride; ++x) {
            uint8_t val = raw[inPos + x];
            uint8_t a = (x >= static_cast<size_t>(bpp)) ? recon[rowStart + x - bpp] : 0;
            uint8_t b = (y > 0) ? recon[prevStart + x] : 0;
            uint8_t c = (y > 0 && x >= static_cast<size_t>(bpp)) ? recon[prevStart + x - bpp] : 0;
            uint8_t res = 0;
            switch (ftype) {
                case 0: res = val; break;
                case 1: res = static_cast<uint8_t>(val + a); break;
                case 2: res = static_cast<uint8_t>(val + b); break;
                case 3: res = static_cast<uint8_t>(val + ((static_cast<int>(a) + static_cast<int>(b)) >> 1)); break;
                case 4: res = static_cast<uint8_t>(val + paethPredictor(a, b, c)); break;
                default: return false;
            }
            recon[rowStart + x] = res;
        }
        inPos += stride;
    }

    outImage.width = static_cast<int>(w);
    outImage.height = static_cast<int>(h);
    outImage.rgba.resize(static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
    const size_t pixels = static_cast<size_t>(w) * static_cast<size_t>(h);

    if (colorType == 6) {
        std::memcpy(outImage.rgba.data(), recon.data(), pixels * 4);
    } else if (colorType == 2) {
        for (size_t i = 0; i < pixels; ++i) {
            outImage.rgba[i * 4 + 0] = recon[i * 3 + 0];
            outImage.rgba[i * 4 + 1] = recon[i * 3 + 1];
            outImage.rgba[i * 4 + 2] = recon[i * 3 + 2];
            outImage.rgba[i * 4 + 3] = 255;
        }
    } else if (colorType == 0) {
        for (size_t i = 0; i < pixels; ++i) {
            uint8_t g = recon[i];
            outImage.rgba[i * 4 + 0] = g;
            outImage.rgba[i * 4 + 1] = g;
            outImage.rgba[i * 4 + 2] = g;
            outImage.rgba[i * 4 + 3] = 255;
        }
    } else if (colorType == 4) {
        for (size_t i = 0; i < pixels; ++i) {
            uint8_t g = recon[i * 2 + 0];
            uint8_t a = recon[i * 2 + 1];
            outImage.rgba[i * 4 + 0] = g;
            outImage.rgba[i * 4 + 1] = g;
            outImage.rgba[i * 4 + 2] = g;
            outImage.rgba[i * 4 + 3] = a;
        }
    } else if (colorType == 3) {
        for (size_t i = 0; i < pixels; ++i) {
            size_t idx = recon[i];
            if (idx * 3 + 2 < plte.size()) {
                outImage.rgba[i * 4 + 0] = plte[idx * 3 + 0];
                outImage.rgba[i * 4 + 1] = plte[idx * 3 + 1];
                outImage.rgba[i * 4 + 2] = plte[idx * 3 + 2];
            }
            outImage.rgba[i * 4 + 3] = (idx < trns.size()) ? trns[idx] : 255;
        }
    }
    return true;
}

}  // namespace axolotl
