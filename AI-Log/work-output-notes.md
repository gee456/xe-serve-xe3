20261208 0920

Request
this kernel is specifically built on Xe2 
I want to make adjustments so it will work with
Xe3 Architecture. The Panther Lake Arc B390 uses the newer Xe3-LPG architecture (8086:b080 / b082 / b084 / b086)

here Are notes on architecture
https://dgpu-docs.intel.com/legacy/supported-hardware/xe-driver-gpus.html
https://www.techpowerup.com/gpu-specs/arc-b390.c4381


Results
xe-serve has been updated to support Intel Xe3-LPG (Panther Lake / Arc B390: 8086:b080 / b082 / b084 / b086) alongside existing Xe2 Battlemage (bmg_g21 / bmg_g31) GPUs.

Architecture Audit (Xe2 → Xe3-LPG / Arc B390)

Auditing all 17 OpenCL sources in kernels/*.cl confirmed that the kernel ISA primitives map directly to Panther Lake's Xe3-LPG architecture (12 Xe3 cores, 96 XMX engines, 16 MB L2, native SIMD16):

Subgroup width: every kernel uses intel_reqd_sub_group_size(16), matching Xe3's native 512-bit SIMD16 vector engines.
Matrix & 2D block I/O: all DPAS builtins (bf16_bf16_matrix_mad_k16, f16_f16_matrix_mad_k16, i8_i8_matrix_mad_k32) and LSC 2D block reads/prefetches/writes (intel_sub_group_2d_block_*, __builtin_IB_subgroup_block_read_flat_*) are supported on Xe3-LPG's XMX and LSC pipelines.
SLM & workgroups: max per-workgroup SLM (~32 KiB) and workgroup sizes (<= 512 in 256-GRF, <= 1024 in 128-GRF) fit comfortably within Xe3's expanded L1$/SLM and thread tracking.
What needed adjustment: device/IP detection, ocloc AOT target probing, the Xe3 Variable Registers per Thread (VRT) grf_count gate in build_all.sh, and unified-memory iGPU MoE host-RAM accounting.
Changes Made

Xe3-LPG device detection & ordered AOT fallback — arch_detect.hpp, l0_runtime.hpp, l0_runtime.cpp

Added centralized detect_gpu_arch_tag() mapping IP 30.0.x and PCI 0xB080..0xB08F (Arc B390 0xB080/B082/B084/B086, Arc B370 0xB081/B083/B085/B087) → ptl_h, and IP 30.1.x / PCI 0xB090/B0A0/B0B0 → ptl_u (preserving bmg_g21 / bmg_g31).
Added ordered AOT probing (aot_arch_candidates() + L0Runtime::has_module()): on ptl_h / ptl_u, load_module() probes *_ptl_h.bin (or *_ptl_u.bin), then *_ptl.bin, then portable SPIR-V JIT (*.spv).
Recorded is_integrated_ (ZE_DEVICE_PROPERTY_FLAG_INTEGRATED) and is_xe3(), logging iGPU/shared=... GiB in --list-devices and startup output.

Unified-memory iGPU MoE RAM accounting — qwen4_model.cpp, gemma4_model.cpp

On integrated GPUs sharing LPDDR5X system memory (l0_.is_integrated_ == true), init_moe_cache() now deducts the planned GPU MoE cache slab footprint from MemAvailable before sizing the pinned host mirror / tier-2 LRU so unified-memory laptops do not overcommit RAM. Discrete GPUs are unaffected.
Updated Qwen4Engine::load_multislot_kernels() (qwen4_model.cpp) to use l0_.has_module().

Xe3-LPG AOT build target & VRT 0-spill gate — build_all.sh, install.sh, check_kernel_pack_diff.py

Added AOT_DEVICES support to kernels/build_all.sh: default (auto) builds bmg_g21 + bmg_g31 and auto-enables ptl_h whenever the local ocloc supports Panther Lake (probing ptl_h, ptl-h, 30.0.4, ptl, overridable via OCLOC_DEVICE_OVERRIDE_PTL_H); explicit AOT_DEVICES=ptl_h builds Xe3-LPG + .spv only and fails closed if ocloc lacks Panther Lake support.
Updated the _decode128 GRF occupancy check from g != 128 or sp != 0 to g > 128 or sp != 0 so Xe3 VRT allocations <= 128 GRF (e.g., 64 / 96 / 128) pass while still blocking > 128 GRF and any register spill.
Extended tools/check_kernel_pack_diff.py to also inspect *_ptl*.bin AOT binaries.

Unit tests & documentation — test_arch_detect_cpu.cpp, HARDWARE-SETUP-GUIDE.md, CHANGELOG.md

Added a 28-case CPU-only unit test for Xe2 and Xe3-LPG IP/PCI detection and fallback chains, added Section I (Intel Arc B390 / Panther Lake) to the hardware setup guide, and updated CHANGELOG.md.
Verification Performed (Windows Host)
python tests/test_kernel_manifest.py — PASS (25 modules listed, 250 gated kernel lookups covered).
tests/audit_static.py Python gates (check_privacy, check_h2d_lifetimes, check_docker_and_release_parity) — PASS (0 leaks across 302 tracked files + new untracked files, 0 unsynced h2d, 75 Docker kernel-pack baseline & 0.12.0 version parity preserved).
Verified kernels/build_all.sh embedded Python syntax, parse_stats + Xe3 VRT <= 128 GRF gate behavior, and tools/check_kernel_pack_diff.py syntax — PASS.
Next Steps on Your Linux Panther Lake (Arc B390) Machine

Because this workspace is on Windows without Linux g++, libze-dev, or intel-ocloc, run these commands on your Linux Arc B390 host (Linux kernel 6.13–6.17+ xe KMD + intel-compute-runtime 26.01+):

bash
# 1. Run full static gates & new CPU arch-detection unit test
python3 tests/audit_static.py
python3 tests/test_kernel_manifest.py
g++ -std=c++20 -O2 -Wall -Wextra -Werror -Isrc tests/test_arch_detect_cpu.cpp -o /tmp/test_arch_detect_cpu && /tmp/test_arch_detect_cpu
# 2. Build Xe3-LPG (ptl_h) AOT kernels + 0-spill verification (or omit AOT_DEVICES=ptl_h to build all)
AOT_DEVICES=ptl_h bash kernels/build_all.sh
# 3. Build xe-serve and confirm Arc B390 detection (arch=ptl_h, iGPU/shared)
cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j
./build/xe-serve --list-devices
# 4. Run live parity smoke test
python3 tests/release_smoke_matrix.py --model /path/to/model

If any kernel reports a register spill or > 128 GRF under IGC's Xe3 backend during step 2, paste the failing module/kernel stats from build_all.sh and we can tune that specific kernel for 0-spill on ptl_h.

