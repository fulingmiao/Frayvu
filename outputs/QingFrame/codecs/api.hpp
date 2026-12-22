#pragma once
#include <stdint.h>

// C ABI shared by WinkNya and its optional-at-startup media library.
// No object owned by one runtime is released by the other. Timestamps use
// 100 ns units throughout, including the original (possibly variable) PTS.
namespace frmedia {
constexpr uint32_t abi=0x00010000;
enum Codec:int { Unknown=-1, H264, HEVC, AV1 };
enum Path:int { Software, NVENC, Windows };
enum Audio:int { Silent, PCM, AAC };
struct Format {
    int width{},height{},fps{},bitrate{},codec{},path{},recording{},quality{};
    int audio{},rate{},channels{},extraSize{};
    const uint8_t* extra{};
};
struct Info {
    int width{},height{},codec{},audio{};
    double fps{};
    int64_t duration{};
};
struct Reader;
struct Writer;
struct Api {
    // Return 0 on success, a negative error on failure. read() returns 1
    // for a picture, 0 for end of stream. The app owns all pixel buffers.
    int (*input)(const wchar_t*,Info*,Reader**);
    int (*read)(Reader*,uint8_t*,int,int64_t*,int64_t*);
    int (*seek)(Reader*,int64_t);
    void (*close)(Reader*);
    int (*output)(const wchar_t*,const Format*,Writer**);
    int (*video)(Writer*,const uint8_t*,int,int64_t,int64_t);
    int (*sound)(Writer*,const uint8_t*,int,int64_t,int64_t);
    int (*finish)(Writer*);
    void (*release)(Writer*);
    void (*error)(int,char*,int);
};
using GetApi=const Api* (*)(uint32_t);
}
