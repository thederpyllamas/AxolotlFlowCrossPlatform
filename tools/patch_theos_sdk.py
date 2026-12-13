#!/usr/bin/env python3
"""
Patches theos/sdks iPhoneOS10.3.sdk to add missing 32-bit ARM (armv7) symbols
for low-level system, runtime, and C++ ABI linkage when targeting Apple A5 / iOS 8.0+.
"""

import sys
import os

def patch_file(path, target, replacement, description):
    if not os.path.isfile(path):
        print(f"[SKIP] {path} not found")
        return
    with open(path, "r", encoding="utf-8") as f:
        content = f.read()
    if replacement.strip() in content:
        print(f"[OK] Already patched: {description}")
        return
    if target not in content:
        print(f"[WARN] Target pattern not found in {path} for {description}")
        return
    content = content.replace(target, replacement, 1)
    with open(path, "w", encoding="utf-8") as f:
        f.write(content)
    print(f"[PATCHED] {description} in {os.path.basename(path)}")

def main():
    sdk_dir = sys.argv[1] if len(sys.argv) > 1 else os.path.expandvars("$THEOS/sdks/iPhoneOS10.3.sdk")
    if not os.path.isdir(sdk_dir):
        print(f"Error: SDK directory does not exist: {sdk_dir}", file=sys.stderr)
        sys.exit(1)

    print(f"Patching Theos SDK at: {sdk_dir}")

    # 1. libobjc.tbd: add _objc_msgSend_stret for armv7 struct return calls
    patch_file(
        os.path.join(sdk_dir, "usr/lib/libobjc.tbd"),
        "_objc_msgSend,",
        "_objc_msgSend, _objc_msgSend_stret, _objc_msgSendSuper_stret,",
        "armv7 struct-return symbols (_objc_msgSend_stret)"
    )

    # 2. libcompiler_rt.tbd: add 32-bit integer arithmetic routines
    patch_file(
        os.path.join(sdk_dir, "usr/lib/system/libcompiler_rt.tbd"),
        "___divti3,",
        "___divsi3, ___divti3, ___modsi3, ___udivsi3, ___umodsi3,",
        "armv7 integer division symbols (___divsi3, ___udivsi3, etc.)"
    )

    # 3. libunwind.tbd: add 32-bit SJLJ exception unwind routines
    patch_file(
        os.path.join(sdk_dir, "usr/lib/system/libunwind.tbd"),
        "__Unwind_Resume,",
        "__Unwind_Resume, __Unwind_SjLj_RaiseException, __Unwind_SjLj_Register, __Unwind_SjLj_Resume, __Unwind_SjLj_Resume_or_Rethrow, __Unwind_SjLj_Unregister,",
        "armv7 SJLJ unwind symbols (__Unwind_SjLj_*)"
    )

    # 4. libc++abi.tbd: add armv7 personality routine
    patch_file(
        os.path.join(sdk_dir, "usr/lib/libc++abi.tbd"),
        "___gxx_personality_v0",
        "___gxx_personality_sj0, ___gxx_personality_v0",
        "armv7 C++ personality symbol (___gxx_personality_sj0)"
    )

    # 5. libc++.1.tbd: add 32-bit basic_streambuf and iostream virtual function symbols
    extra_armv7 = [
        "__ZNSt3__115basic_streambufIcNS_11char_traitsIcEEE6setbufEPci",
        "__ZNSt3__115basic_streambufIcNS_11char_traitsIcEEE6xsgetnEPci",
        "__ZNSt3__115basic_streambufIcNS_11char_traitsIcEEE6xsputnEPKci",
        "__ZThn8_NSt3__114basic_iostreamIcNS_11char_traitsIcEEED0Ev",
        "__ZThn8_NSt3__114basic_iostreamIcNS_11char_traitsIcEEED1Ev",
        "__ZTv0_n12_NSt3__113basic_istreamIcNS_11char_traitsIcEEED0Ev",
        "__ZTv0_n12_NSt3__113basic_istreamIcNS_11char_traitsIcEEED1Ev",
        "__ZTv0_n12_NSt3__113basic_ostreamIcNS_11char_traitsIcEEED0Ev",
        "__ZTv0_n12_NSt3__113basic_ostreamIcNS_11char_traitsIcEEED1Ev",
        "__ZTv0_n12_NSt3__114basic_iostreamIcNS_11char_traitsIcEEED0Ev",
        "__ZTv0_n12_NSt3__114basic_iostreamIcNS_11char_traitsIcEEED1Ev",
    ]
    patch_file(
        os.path.join(sdk_dir, "usr/lib/libc++.1.tbd"),
        "__ZNSt3__115basic_streambufIcNS_11char_traitsIcEEE6setbufEPcl,",
        "__ZNSt3__115basic_streambufIcNS_11char_traitsIcEEE6setbufEPcl, " + ", ".join(extra_armv7) + ",",
        "armv7 32-bit libc++ stream symbols"
    )

    print("All SDK patches checked/applied successfully.")

if __name__ == "__main__":
    main()
