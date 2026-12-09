// CPU-only unit tests for GPU IP-version / PCI-ID detection and AOT fallback ordering.
//   g++ -std=c++20 -O2 -Wall -Wextra -Werror -Isrc tests/test_arch_detect_cpu.cpp -o /tmp/test_arch_detect_cpu
//   /tmp/test_arch_detect_cpu
#include "arch_detect.hpp"

#include <cstdio>
#include <string>
#include <vector>

namespace {

int failures = 0;

uint32_t make_ip(uint32_t major, uint32_t minor, uint32_t rev = 0) {
    return ((major & 0x3FFu) << 22) | ((minor & 0xFFu) << 14) | (rev & 0x3FFFu);
}

void check(bool ok, const std::string& name) {
    if (ok) {
        std::printf("[PASS] %s\n", name.c_str());
    } else {
        std::printf("[FAIL] %s\n", name.c_str());
        ++failures;
    }
}

} // namespace

int main() {
    // Xe2-HPG Battlemage (BMG-G21 / BMG-G31)
    check(xe2::detect_gpu_arch_tag(make_ip(20, 1, 0), 0xE20Bu) == "bmg_g21", "IP 20.1.0 + 0xE20B -> bmg_g21");
    check(xe2::detect_gpu_arch_tag(0, 0xE20Bu) == "bmg_g21", "PCI fallback 0xE20B -> bmg_g21");
    check(xe2::detect_gpu_arch_tag(0, 0xE212u) == "bmg_g21", "PCI fallback 0xE212 -> bmg_g21");
    check(xe2::detect_gpu_arch_tag(make_ip(20, 2, 0), 0xE220u) == "bmg_g31", "IP 20.2.0 + 0xE220 -> bmg_g31");
    check(xe2::detect_gpu_arch_tag(0, 0xE221u) == "bmg_g31", "PCI fallback 0xE221 -> bmg_g31");
    check(!xe2::is_xe3_arch(make_ip(20, 1, 0), "bmg_g21"), "bmg_g21 is not Xe3");
    check(!xe2::is_xe3_arch(make_ip(20, 2, 0), "bmg_g31"), "bmg_g31 is not Xe3");

    // Xe3-LPG Panther Lake-H: Arc B390 (8086:b080 / b082 / b084 / b086) & Arc B370 (b081 / b083 / b085 / b087)
    check(xe2::detect_gpu_arch_tag(make_ip(30, 0, 4), 0xB080u) == "ptl_h", "IP 30.0.4 + 0xB080 (Arc B390) -> ptl_h");
    check(xe2::detect_gpu_arch_tag(make_ip(30, 0, 0), 0xB082u) == "ptl_h", "IP 30.0.0 + 0xB082 (Arc B390) -> ptl_h");
    check(xe2::detect_gpu_arch_tag(0, 0xB080u) == "ptl_h", "PCI fallback 0xB080 (Arc B390) -> ptl_h");
    check(xe2::detect_gpu_arch_tag(0, 0xB082u) == "ptl_h", "PCI fallback 0xB082 (Arc B390) -> ptl_h");
    check(xe2::detect_gpu_arch_tag(0, 0xB084u) == "ptl_h", "PCI fallback 0xB084 (Arc B390) -> ptl_h");
    check(xe2::detect_gpu_arch_tag(0, 0xB086u) == "ptl_h", "PCI fallback 0xB086 (Arc B390) -> ptl_h");
    check(xe2::detect_gpu_arch_tag(0, 0xB081u) == "ptl_h", "PCI fallback 0xB081 (Arc B370) -> ptl_h");
    check(xe2::detect_gpu_arch_tag(0, 0xB087u) == "ptl_h", "PCI fallback 0xB087 (Arc B370) -> ptl_h");
    check(xe2::is_xe3_arch(make_ip(30, 0, 4), "ptl_h"), "IP 30.0.4 + ptl_h is Xe3");
    check(xe2::is_xe3_arch(0, "ptl_h"), "ptl_h tag is Xe3 even without ipVersion");

    // Xe3-LPG Panther Lake-U (8086:b090 / b0a0 / b0b0)
    check(xe2::detect_gpu_arch_tag(make_ip(30, 1, 0), 0xB0A0u) == "ptl_u", "IP 30.1.0 + 0xB0A0 (PTL-U) -> ptl_u");
    check(xe2::detect_gpu_arch_tag(0, 0xB090u) == "ptl_u", "PCI fallback 0xB090 (PTL-U) -> ptl_u");
    check(xe2::detect_gpu_arch_tag(0, 0xB0A0u) == "ptl_u", "PCI fallback 0xB0A0 (PTL-U) -> ptl_u");
    check(xe2::detect_gpu_arch_tag(0, 0xB0B0u) == "ptl_u", "PCI fallback 0xB0B0 (PTL-U) -> ptl_u");
    check(xe2::is_xe3_arch(make_ip(30, 1, 0), "ptl_u"), "IP 30.1.0 + ptl_u is Xe3");

    // Unknown device -> portable SPIR-V JIT
    check(xe2::detect_gpu_arch_tag(make_ip(12, 70, 0), 0x56A0u).empty(), "Alchemist 0x56A0 -> empty (SPIR-V JIT)");
    check(xe2::detect_gpu_arch_tag(0, 0x1234u).empty(), "Unknown PCI 0x1234 -> empty (SPIR-V JIT)");

    // AOT candidate fallback chains
    check(xe2::aot_arch_candidates("ptl_h") == std::vector<std::string>({"ptl_h", "ptl"}), "ptl_h probes ptl_h then ptl");
    check(xe2::aot_arch_candidates("ptl_u") == std::vector<std::string>({"ptl_u", "ptl"}), "ptl_u probes ptl_u then ptl");
    check(xe2::aot_arch_candidates("bmg_g21") == std::vector<std::string>({"bmg_g21"}), "bmg_g21 probes bmg_g21 only");
    check(xe2::aot_arch_candidates("").empty(), "empty arch_tag has no AOT candidates");

    if (failures == 0) std::printf("28 passed, 0 failed\n");
    return failures == 0 ? 0 : 1;
}
