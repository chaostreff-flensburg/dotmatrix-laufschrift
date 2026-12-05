// Scrolling text output using the Parola library
//
// MD_Parola library can be found at https://github.com/MajicDesigns/MD_Parola
// MD_MAX72XX library can be found at https://github.com/MajicDesigns/MD_MAX72XX

#include "display.h"

#include <cstdint>
#include <cstdio>

// MD_MAX72xx.h always emits an informational #warning and a portability warning we cannot fix upstream.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcpp"
#pragma GCC diagnostic ignored "-Wexpansion-to-defined"
#include <MD_Parola.h>
#pragma GCC diagnostic pop

#include "config.h"
#include "font.h"
#include "logging.h"

namespace dotmatrix::display {
namespace {

constexpr const char* logTag = "display";
constexpr MD_MAX72XX::moduleType_t hardwareType = MD_MAX72XX::FC16_HW;
constexpr textEffect_t scrollEffect = PA_SCROLL_LEFT;
constexpr textPosition_t scrollAlignment = PA_LEFT;

constexpr uint8_t firstMultiByte = 0x80;
constexpr uint8_t latin1LeadLow = 0xC2;
constexpr uint8_t latin1LeadHigh = 0xC3;
constexpr uint8_t leadPayloadMask = 0x1F;
constexpr uint8_t continuationMask = 0xC0;
constexpr uint8_t continuationPattern = 0x80;
constexpr uint8_t continuationPayloadMask = 0x3F;
constexpr uint8_t bitsPerContinuation = 6;

MD_Parola parola(hardwareType, dataPin, clockPin, chipSelectPin, matrixModuleCount);

// Parola keeps a pointer to this buffer while it scrolls.
Message shownText{};
uint8_t currentIntensity = usbHostLedIntensity;

// The font is indexed by ISO 8859-1. U+0080..U+00FF arrive as two UTF-8 bytes starting with 0xC2 or 0xC3;
// every other multi-byte character has no glyph and is dropped. Converts in place, the result is never longer.
void convertUtf8ToLatin1(Message& text) {
    size_t writeIndex = 0;
    for (size_t readIndex = 0; readIndex < text.size() && text[readIndex] != '\0'; readIndex++) {
        const auto leadByte = static_cast<uint8_t>(text[readIndex]);
        if (leadByte < firstMultiByte) {
            text[writeIndex] = text[readIndex];
            writeIndex++;
            continue;
        }
        const bool isLatin1Lead = leadByte == latin1LeadLow || leadByte == latin1LeadHigh;
        const auto nextByte = readIndex + 1 < text.size() ? static_cast<uint8_t>(text[readIndex + 1]) : 0;
        if (isLatin1Lead && (nextByte & continuationMask) == continuationPattern) {
            const auto latin1 =
                    ((leadByte & leadPayloadMask) << bitsPerContinuation) | (nextByte & continuationPayloadMask);
            text[writeIndex] = static_cast<char>(latin1);
            writeIndex++;
            readIndex++;
        }
    }
    text[writeIndex] = '\0';
}

} // namespace

ErrorCode begin() {
    if (!parola.begin()) return ErrorCode::DisplayInitFailed;

    // Start dim; full brightness only once setUsbHostPowered(false) confirms there is no PC attached.
    parola.setIntensity(currentIntensity);
    parola.setInvert(false);
    parola.setFont(extendedAsciiFont.data());
    // An empty first pass ends immediately, so the ticker picks the first real message right away.
    showMessage("");
    return ErrorCode::Ok;
}

bool update() {
    return parola.displayAnimate();
}

void showMessage(const char* utf8Message) {
    std::snprintf(shownText.data(), shownText.size(), "%s", utf8Message);
    convertUtf8ToLatin1(shownText);
    parola.displayText(shownText.data(), scrollAlignment, scrollSpeed, scrollPauseMillis, scrollEffect, scrollEffect);
}

void setUsbHostPowered(bool hostPowered) {
    const uint8_t intensity = hostPowered ? usbHostLedIntensity : ledIntensity;
    if (intensity == currentIntensity) return;
    currentIntensity = intensity;
    parola.setIntensity(intensity);
    LOG_INFO(logTag, "brightness %u (%s)", static_cast<unsigned>(intensity), hostPowered ? "USB host" : "charger");
}

} // namespace dotmatrix::display
