# Rediviva Package Maintenance Tiers

## Tier 1: Network and security (weekly check, Mondays 11:00 AM CST)
Check upstream releases and security advisories (CVEs):
- openssl
- openssh
- tailscale
- samba
- iwd
- bluez
- linux kernel (projects/Rediviva/packages/linux/package.mk)

## Tier 2: User-facing and performance (monthly check, 1st of month)
Bump when upstream ships meaningful fixes or features:
- mesa
- retroarch (tagged releases newer than v1.22.2 only; do not pin untagged master commits)
- standalone emulators: dsperate-sa, scummvm-sa, ppsspp-sa, flycast-sa, arqn64-sa, pico-8
- pipewire and wireplumber
- SDL2
- linux-firmware

## Tier 3: Plumbing and host build tools (leave alone unless required)
Only bump when a Tier 1 or Tier 2 update requires a higher minimum version, or during an intentional ROCKNIX sync:
- glibc, gcc, llvm, cmake, meson, ninja, host build tools, and small shared libraries
