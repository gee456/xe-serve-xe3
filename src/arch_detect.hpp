#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace xe2 {

// Maps Level-Zero ze_device_ip_version_ext_t::ipVersion + PCI deviceId to the
// canonical xe-serve AOT kernel suffix ("" means portable SPIR-V JIT fallback).
//
// Supported Intel GPU families:
//   - Xe2-HPG Battlemage (discrete):
//       ip 20.1.x / PCI 0xE200..0xE21F -> "bmg_g21" (Arc Pro B50 / B60, Arc B580 / B570)
//       ip 20.2.x / PCI 0xE220..0xE22F -> "bmg_g31" (Arc Pro B65 / B70)
//   - Xe3-LPG Panther Lake (integrated):
//       ip 30.0.x / PCI 0xB080..0xB08F -> "ptl_h"   (Arc B390: 0xB080/0xB082/0xB084/0xB086;
//                                                    Arc B370: 0xB081/0xB083/0xB085/0xB087)
//       ip 30.1.x / PCI 0xB090, 0xB0A0, 0xB0B0 -> "ptl_u" (Panther Lake-U Xe3-LPG)
inline std::string detect_gpu_arch_tag(uint32_t ip_version, uint32_t device_id) {
    const uint32_t ip_major = (ip_version >> 22) & 0x3FFu;
    const uint32_t ip_minor = (ip_version >> 14) & 0xFFu;
    if (ip_major == 20u && ip_minor == 1u) return "bmg_g21";
    if (ip_major == 20u && ip_minor == 2u) return "bmg_g31";
    if (ip_major == 30u && ip_minor == 0u) return "ptl_h";
    if (ip_major == 30u && ip_minor == 1u) return "ptl_u";
    if ((device_id & 0xFFF0u) == 0xE200u || (device_id & 0xFFF0u) == 0xE210u) return "bmg_g21";
    if ((device_id & 0xFFF0u) == 0xE220u) return "bmg_g31";
    if ((device_id & 0xFFF0u) == 0xB080u) return "ptl_h";
    if (device_id == 0xB090u || device_id == 0xB0A0u || device_id == 0xB0B0u) return "ptl_u";
    return "";
}

inline bool is_xe3_arch(uint32_t ip_version, const std::string& arch_tag) {
    const uint32_t ip_major = (ip_version >> 22) & 0x3FFu;
    return ip_major == 30u || arch_tag == "ptl_h" || arch_tag == "ptl_u" || arch_tag == "ptl";
}

// Ordered AOT binary suffixes to probe before falling back to portable SPIR-V JIT.
// For Panther Lake Xe3-LPG, accept either the specific variant binary (*_ptl_h.bin / *_ptl_u.bin)
// or a generic Panther Lake binary (*_ptl.bin) built with `ocloc -device ptl`.
inline std::vector<std::string> aot_arch_candidates(const std::string& arch_tag) {
    if (arch_tag.empty()) return {};
    if (arch_tag == "ptl_h" || arch_tag == "ptl_u") return {arch_tag, "ptl"};
    return {arch_tag};
}

} // namespace xe2
