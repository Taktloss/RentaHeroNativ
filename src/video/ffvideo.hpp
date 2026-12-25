// SPDX-License-Identifier: GPL-3.0-or-later
// VideoDecoder über FFmpeg (Cinepak, Indeo 3/5), bildweise ohne Uhr (docs/VIDEO.md).
#pragma once

#include <memory>
#include <string>

#include "core/bytes.hpp"
#include "engine/aviimage.hpp"

namespace rah {

// AVI aus dem Speicher öffnen; nullptr bei Fehler. smooth: Schalter der Port-Option „Videos glätten“,
// wird bei jedem Bild gelesen (nullptr = aus); muss den Dekoder überleben
std::unique_ptr<VideoDecoder> openFfmpegVideo(Bytes data, std::string* error, const bool* smooth = nullptr);

}  // namespace rah
