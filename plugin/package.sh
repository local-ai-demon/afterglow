#!/bin/bash
# package.sh VERSION [FSRSDK] [DLSSSDK] [MOCHI] [XESSSDK] (LISTS=folder with GAME.bin, the shader lists of devtools/psoscan; default ../toolchain/shader-lists): rhi/out/Afterglow.dll as archives a mod manager installs (the top folder is the game's Data), one for each
# game version -> rhi/out/Afterglow vVERSION - GAME.zip. The DLL is the same in each (it finds out which game it is in); the README differs.
# FSRSDK, DLSSSDK: the folders of AMD's FSR SDK and NVIDIA's DLSS SDK (rel/*.dll, LICENSE.txt); their files are then put in with their licences.
# XESSSDK: the unpacked folder of Intel's XeSS SDK (bin/*.dll, LICENSE.txt, third-party-programs.txt): XeSS-SR, XeSS-FG and XeLL, unchanged and with their notices, as its licence asks.
# tools/get-gpu-files.sh stays out: Nexus Mods quarantines archives with a script that downloads files.
# NVIDIA's go only into an archive whose DLL is built with that SDK: its licence does not allow them on their own.
# MOCHI: the folder devtools/mochi/build.sh fills. Never with NVIDIA's network in it: the player's own nvngx_dlssnr.dll gives that (docs/neural_rendering.md).
cd "$(dirname "$(realpath "$0")")/.." || exit 1
v=${1:?usage: package.sh VERSION [FSRSDK] [DLSSSDK]}; [ -f rhi/out/Afterglow.dll ] || { echo "build it first: devtools/linux/README.md"; exit 1; }
[ -z "$3" ] || grep -qa nvngx_dlssd rhi/out/Afterglow.dll || { echo "this Afterglow.dll is built without NVIDIA's SDK"; exit 1; }
for pair in 1.10.163/0.6.23 1.11.240/0.7.9; do game=${pair%/*} f4se=${pair#*/}
  O=rhi/out/pack; rm -rf $O; P=$O/F4SE/Plugins; mkdir -p $P/Afterglow; zip="rhi/out/Afterglow v$v - $game.zip"; rm -f "$zip"
  cp rhi/out/Afterglow.dll $P/; cp LICENSE-f4rhi.md $P/Afterglow/
  grep -qa "stand-in, not a driver" rhi/out/Afterglow.dll && { echo "this Afterglow.dll is a test build (F4NVAPI=fake)"; exit 1; }
  grep -qa "NvAPI initialised" rhi/out/Afterglow.dll && cp third_party/nvapi/License.txt $P/Afterglow/LICENSE-NVIDIA-NvAPI.txt
  { printf '# Afterglow v%s for Fallout 4 %s\n\nNeeds Fallout 4 **%s** and **F4SE %s**. Another game version has a download of its own.\n\n' "$v" "$game" "$game" "$f4se"; sed 1d plugin/README.md; } > $P/Afterglow/README.md
  L=${LISTS:-../toolchain/shader-lists}/$game.bin; [ -s "$L" ] || { echo "no shader list for $game: $L (devtools/psoscan)"; exit 1; }
  cp "$L" $P/Afterglow/shader-list.bin; cp plugin/files/banner.jpg $P/Afterglow/
  mkdir -p $P/Afterglow/Rain && cp plugin/files/rain/*.dds $P/Afterglow/Rain/ || exit 1
  if [ -n "$2" ]; then K=$2/Kits/FidelityFX
    cp "$K"/signedbin/amd_fidelityfx_{loader,upscaler,framegeneration,denoiser}_dx12.dll $P/Afterglow/ && cp "$K/docs/license.md" $P/Afterglow/LICENSE-AMD-FidelityFX.md || { echo "not AMD's FSR SDK: $2"; exit 1; }; fi
  if [ -n "$3" ]; then cp "$3"/rel/nvngx_dlss{,d,g}.dll $P/Afterglow/ && cp "$3/LICENSE.txt" $P/Afterglow/LICENSE-NVIDIA-DLSS.txt || { echo "not NVIDIA's DLSS SDK: $3"; exit 1; }; fi
  if [ -n "$5" ]; then grep -qa xessD3D12Execute rhi/out/Afterglow.dll || { echo "this Afterglow.dll is built without Intel's SDK"; exit 1; }
    cp "$5"/bin/libxe{ss,ss_fg,ll}.dll $P/Afterglow/ && cp "$5/LICENSE.txt" $P/Afterglow/LICENSE-Intel-XeSS.txt && cp "$5/third-party-programs.txt" $P/Afterglow/LICENSE-Intel-XeSS-third-party.txt || { echo "not Intel's XeSS SDK: $5"; exit 1; }; fi
  if [ -n "$4" ]; then mkdir -p $P/Afterglow/Mochi
    for d in proton-rdna3 proton-rdna4 windows; do [ -f "$4/$d/AfterglowMochi.dll" ] || { echo "no Mochi companion: $4/$d"; exit 1; }
      mkdir -p $P/Afterglow/Mochi/$d/dlssnr-amd; cp "$4/$d/AfterglowMochi.dll" "$4/$d/Mochi-THIRD_PARTY.md" $P/Afterglow/Mochi/$d/; cp -r "$4/$d/dlssnr-amd/shaders" $P/Afterglow/Mochi/$d/dlssnr-amd/
      diff -rq "$4/$d/dlssnr-amd/shaders" $P/Afterglow/Mochi/$d/dlssnr-amd/shaders || { echo "not all of Mochi's files were copied: $d"; exit 1; }; done   # (0.8.3: a file went missing on the way once)
    cp "$4/LICENSES.txt" $P/Afterglow/Mochi/ || exit 1; sed 's/$/\r/' docs/neural_rendering.md > "$P/Afterglow/NEURAL RENDERING - SETUP.txt"; fi
  # Nothing of NVIDIA's network, and nothing Nexus Mods would not take: these kinds of file only
  bad=$(find $O -type f \( -iname '*dlssnr*.bin' -o -iname '*dlssnr*.dll' -o -iname '*.cache' -o -size +100M -o ! \( -name '*.dll' -o -name '*.spv' -o -name '*.txt' -o -name '*.md' -o -name '*.jpg' -o -name '*.dds' -o -name shader-list.bin \) \)); [ -z "$bad" ] || { echo "must not be in the archive:"; echo "$bad"; exit 1; }
  python3 -I -c 'import shutil,sys; shutil.make_archive(sys.argv[1][:-4], "zip", "rhi/out/pack")' "$zip" && python3 -I -m zipfile -t "$zip" && ls -l "$zip"
  files=$(find $O -type f | wc -l); [ "$files" = "${before:-$files}" ] && [ "$files" = "$(python3 -I -c 'import zipfile,sys; print(sum(not i.is_dir() for i in zipfile.ZipFile(sys.argv[1]).infolist()))' "$zip")" ] || { echo "the archives do not hold the same files: $files, ${before:-}"; exit 1; }; before=$files; rm -rf $O
done
