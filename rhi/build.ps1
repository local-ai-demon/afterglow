# Builds f4rhi.dll and its test program with the Visual Studio 2022 x64 toolset into rhi\out\.
# -Nrd links NVIDIA's NRD denoisers in (F4RHI_RTDENOISE=nrd; rt\rt_nrd.cpp, docs\port\rt_nrd.md): the SDK's headers and
# shader include files from -NrdSdk, the static library rt\nrd\build_nrd.ps1 built at -NrdLib\NRD.lib. Nothing of the
# SDK is copied into the repository and no DLL is added. Without -Nrd the DLL is what it was: the switch then logs that
# this build has no NRD and the passes' own denoiser runs.
# -NoRr: without DLSS Ray Reconstruction (F4RHI_DLSS_RR then logs that this build has none); also what happens by itself when the SDK folder has no dlssd headers.
# -NoFsr: without AMD's FSR SDK (F4FSR_OFF); also what happens by itself when -Fsr has no SDK. Only its headers are used to build. To run, put
# amd_fidelityfx_loader_dx12.dll and amd_fidelityfx_upscaler_dx12.dll (Kits\FidelityFX\signedbin, SDK 2.4) beside f4rhi.dll; for F4RHI_RTDENOISE=fsr amd_fidelityfx_denoiser_dx12.dll too.
# -NoDlss: without NVIDIA's DLSS SDK (F4DLSS_OFF): no DLSS, Ray Reconstruction or frame generation, and nothing of NVIDIA's is needed to build.
# Also what happens by itself when the default SDK folder is not there; a folder named with -Dlss that is not an SDK stops the build.
param([string]$Dlss = 'C:\F4Toolchain\DLSS', [string]$Nvapi = 'C:\F4Toolchain\nvapi', [string]$Xess = 'C:\F4Toolchain\xess', [switch]$NoGgxTable, [switch]$Nrd, [string]$NrdSdk = 'C:\F4Toolchain\nrd', [string]$NrdLib = 'C:\F4Toolchain\nrd_build', [switch]$NoRr, [switch]$NoDlss, [string]$Fsr = 'C:\F4Toolchain\FidelityFX-SDK', [switch]$NoFsr)
$ErrorActionPreference = 'Stop'
$ngx = (-not $NoDlss) -and (Test-Path (Join-Path $Dlss 'include\nvsdk_ngx.h'))
if (-not $ngx -and -not $NoDlss -and $PSBoundParameters.ContainsKey('Dlss')) { throw "no DLSS SDK at $Dlss (include\nvsdk_ngx.h is not there); -NoDlss builds without it" }
if (-not $ngx) { Write-Host 'DLSS left out of this build (F4DLSS_OFF)' }
$ffx = Join-Path $Fsr 'Kits\FidelityFX'; $fsrOn = (-not $NoFsr) -and (Test-Path (Join-Path $ffx 'upscalers\include\ffx_upscale.h')) -and (Test-Path (Join-Path $ffx 'denoisers\include\ffx_denoiser.h'))
if (-not $fsrOn -and -not $NoFsr -and $PSBoundParameters.ContainsKey('Fsr')) { throw "no FSR SDK at $Fsr (Kits\FidelityFX\upscalers\include\ffx_upscale.h is not there); -NoFsr builds without it" }
if (-not $fsrOn) { Write-Host 'FSR left out of this build (F4FSR_OFF)' }
$fsrInc = if ($fsrOn) { ' /I"' + $ffx + '\api\include" /I"' + $ffx + '\upscalers\include" /I"' + $ffx + '\denoisers\include" /I"' + $ffx + '\framegeneration\include" /I"' + $ffx + '\framegeneration\fsr3\dx12"' } else { ' /DF4FSR_OFF' }
# Intel's XeSS SDK (-Xess, its inc folder; 3.0.2): only its headers are used to build. To run, put libxess.dll beside f4rhi.dll. Without the SDK: F4XESS_OFF.
$xessInc = if (Test-Path (Join-Path $Xess 'inc\xess\xess_d3d12.h')) { ' /I"' + $Xess + '\inc"' } else { Write-Host 'XeSS left out of this build (F4XESS_OFF)'; ' /DF4XESS_OFF' }
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1
if (-not $vs) { throw 'Visual Studio C++ tools not found' }
$out = Join-Path $here 'out'; New-Item -ItemType Directory -Force $out | Out-Null
$vars = '"' + $vs + '\VC\Auxiliary\Build\vcvars64.bat" >nul'

# shaders that need shader model 6 (ray queries) are compiled here with dxc into headers the DLL includes
. (Join-Path $here '..\devtools\find_sdk.ps1')
$dxc = Find-SdkTool 'dxc.exe'
if (-not $dxc) { throw 'dxc.exe not found in the Windows SDK' }
& $dxc.FullName -nologo -T ps_6_5 -E main -O3 -Vn kRayTestPs -Fh (Join-Path $out 'raytest_ps.h') (Join-Path $here 'shaders\raytest.hlsl') | Out-Null
if ($LASTEXITCODE) { throw "dxc failed ($LASTEXITCODE)" }
& $dxc.FullName -nologo -T vs_6_0 -E vsmain -O3 -Vn kRayTestVs -Fh (Join-Path $out 'raytest_vs.h') (Join-Path $here 'shaders\raytest.hlsl') | Out-Null
if ($LASTEXITCODE) { throw "dxc failed ($LASTEXITCODE)" }
& $dxc.FullName -nologo -T vs_6_0 -E vs -O3 -Vn kRainVs -Fh (Join-Path $out 'rain_vs.h') (Join-Path $here 'shaders\rain.hlsl') | Out-Null
if ($LASTEXITCODE) { throw "dxc failed ($LASTEXITCODE)" }
& $dxc.FullName -nologo -T ps_6_0 -E ps -O3 -Vn kRainPs -Fh (Join-Path $out 'rain_ps.h') (Join-Path $here 'shaders\rain.hlsl') | Out-Null
if ($LASTEXITCODE) { throw "dxc failed ($LASTEXITCODE)" }
& $dxc.FullName -nologo -T vs_6_0 -E vsmain -O3 -Vn kRayViewVs -Fh (Join-Path $out 'rayview_vs.h') (Join-Path $here 'shaders\rayview.hlsl') | Out-Null
if ($LASTEXITCODE) { throw "dxc failed ($LASTEXITCODE)" }
& $dxc.FullName -nologo -T ps_6_5 -E main -O3 -Vn kAoPs -Fh (Join-Path $out 'ao_ps.h') (Join-Path $here 'shaders\ao.hlsl') | Out-Null
if ($LASTEXITCODE) { throw "dxc failed ($LASTEXITCODE)" }
& $dxc.FullName -nologo -T ps_6_5 -E main -O3 -Vn kLightMaskPs -Fh (Join-Path $out 'lightmask_ps.h') (Join-Path $here 'shaders\lightmask.hlsl') | Out-Null
if ($LASTEXITCODE) { throw "dxc failed ($LASTEXITCODE)" }
& $dxc.FullName -nologo -T ps_6_5 -E main -O3 -Vn kRayViewPs -Fh (Join-Path $out 'rayview_ps.h') (Join-Path $here 'shaders\rayview.hlsl') | Out-Null
if ($LASTEXITCODE) { throw "dxc failed ($LASTEXITCODE)" }
# the classic mode: the pixel shader depth-only draws get while something is cut open (classic\cut.hlsli)
& $dxc.FullName -nologo -T ps_6_5 -E main -O3 -DF4CUT_MAPONLY -Vn kCutDepthPs -Fh (Join-Path $out 'cut_depth_ps.h') (Join-Path $here 'classic\cut_depth.hlsl') | Out-Null
if ($LASTEXITCODE) { throw "dxc failed ($LASTEXITCODE)" }
& $dxc.FullName -nologo -T ps_6_5 -E main -O3 -Vn kCutDepthObjPs -Fh (Join-Path $out 'cut_depth_obj_ps.h') (Join-Path $here 'classic\cut_depth.hlsl') | Out-Null
if ($LASTEXITCODE) { throw "dxc failed ($LASTEXITCODE)" }
# sun shafts without the cascades (F4RHI_GODRAYS; sun\godrays.inl): the trace, and the text of rt\rt_godrays.hlsli for the
# apply shader the DLL compiles at run time (so the game, the trace and rt\test all march and scatter with the same code)
& $dxc.FullName -nologo -T ps_6_5 -E main -O3 -Vn kGodraysPs -Fh (Join-Path $out 'godrays_ps.h') (Join-Path $here 'shaders\godrays.hlsl') | Out-Null
if ($LASTEXITCODE) { throw "dxc failed ($LASTEXITCODE)" }
& $dxc.FullName -nologo -T ps_6_5 -E main -O3 -Vn kSmokePs -Fh (Join-Path $out 'smoke_ps.h') (Join-Path $here 'shaders\smoke.hlsl') | Out-Null
& $dxc.FullName -nologo -T ps_6_5 -E main -O3 -Vn kAirPs -Fh (Join-Path $out 'air_ps.h') (Join-Path $here 'shaders\air.hlsl') | Out-Null
if ($LASTEXITCODE) { throw "dxc failed ($LASTEXITCODE)" }
[IO.File]::WriteAllText((Join-Path $out 'godrays_hlsli.h'), "static const char kGodraysHlsli[] = R`"f4rhi(`n" + [IO.File]::ReadAllText((Join-Path $here 'rt\rt_godrays.hlsli')) + ")f4rhi`";`n")

# the ray tracing passes of rhi\rt (F4RHI_SOFTSHADOWS, F4RHI_GI): compute shaders, headers into rhi\out\rt (rt\rt_passes.cpp includes them)
$rtOut = Join-Path $out 'rt'; New-Item -ItemType Directory -Force $rtOut | Out-Null
. (Join-Path $here 'rt\one_query.ps1')
foreach ($s in @(@('rt_prep.hlsl', 'main', 'kRtPrepCs', 'rt_prep_cs.h'), @('rt_shadow.hlsl', 'main', 'kRtShadowCs', 'rt_shadow_cs.h'), @('rt_gi.hlsl', 'trace', 'kRtGiTraceCs', 'rt_gi_trace_cs.h'),
                     @('rt_gi.hlsl', 'tracePacked', 'kRtGiPackedCs', 'rt_gi_packed_cs.h'), @('rt_gi.hlsl', 'traceHalf', 'kRtGiHalfCs', 'rt_gi_half_cs.h'), @('rt_regen.hlsl', 'guides', 'kRtRegenCs', 'rt_regen_cs.h'), @('rt_gi.hlsl', 'upsample', 'kRtGiUpsampleCs', 'rt_gi_upsample_cs.h'), @('rt_gi.hlsl', 'downsample', 'kRtGiDownsampleCs', 'rt_gi_downsample_cs.h'), @('rt_denoise.hlsl', 'temporal', 'kRtTemporalCs', 'rt_temporal_cs.h'), @('rt_denoise.hlsl', 'atrous', 'kRtAtrousCs', 'rt_atrous_cs.h'), @('rt_denoise.hlsl', 'spots_give', 'kRtSpotsGiveCs', 'rt_spots_give_cs.h'), @('rt_denoise.hlsl', 'spots_take', 'kRtSpotsTakeCs', 'rt_spots_take_cs.h'), @('rt_denoise.hlsl', 'change', 'kRtChangeCs', 'rt_change_cs.h'),
                     @('rt_lights.hlsl', 'trace', 'kRtLightsTraceCs', 'rt_lights_trace_cs.h'), @('rt_lights.hlsl', 'accumulate', 'kRtLightsAccumulateCs', 'rt_lights_accumulate_cs.h'), @('rt_lights.hlsl', 'resolve', 'kRtLightsResolveCs', 'rt_lights_resolve_cs.h'), @('rt_lights.hlsl', 'down', 'kRtLightsDownCs', 'rt_lights_down_cs.h'), @('rt_lights.hlsl', 'census', 'kRtLightsCensusCs', 'rt_lights_census_cs.h'),
                     @('rt_reflect.hlsl', 'trace', 'kRtReflTraceCs', 'rt_refl_trace_cs.h'), @('rt_reflect.hlsl', 'temporal', 'kRtReflTemporalCs', 'rt_refl_temporal_cs.h'),   # ray-traced reflections (F4RHI_RTREFLECT; rt\rt_reflect.cpp)
                     @('rt_reflect.hlsl', 'atrous', 'kRtReflAtrousCs', 'rt_refl_atrous_cs.h'), @('rt_reflect.hlsl', 'resolve', 'kRtReflResolveCs', 'rt_refl_resolve_cs.h'), @('rt_reflect.hlsl', 'water', 'kRtReflWaterCs', 'rt_refl_water_cs.h'),
                     @('rt_restir_gi.hlsl', 'rg_prep', 'kRtRestirPrepCs', 'rt_restir_prep_cs.h'), @('rt_restir_gi.hlsl', 'rg_sample', 'kRtRestirSampleCs', 'rt_restir_sample_cs.h'), @('rt_restir_gi.hlsl', 'rg_sample_packed', 'kRtRestirSamplePackedCs', 'rt_restir_sample_packed_cs.h'),   # ReSTIR GI (F4RHI_GI=restir; rt\rt_restir_gi.cpp)
                     @('rt_path_gi.hlsl', 'rg_sample', 'kRtPathSampleCs', 'rt_path_sample_cs.h'), @('rt_path_reflect.hlsl', 'trace', 'kRtPathReflectCs', 'rt_path_reflect_cs.h'),   # the path tracer (F4RHI_PATHTRACE; rt\rt_path.hlsli)
                     @('rt_restir_gi.hlsl', 'rg_spatial', 'kRtRestirSpatialCs', 'rt_restir_spatial_cs.h'), @('rt_restir_gi.hlsl', 'rg_upsample', 'kRtRestirUpsampleCs', 'rt_restir_upsample_cs.h'),
                     @('rt_glass.hlsl', 'glass', 'kRtGlassCs', 'rt_glass_cs.h'), @('rt_player.hlsl', 'player', 'kRtPlayerCs', 'rt_player_cs.h'), @('rt_cache.hlsl', 'cache_list', 'kRtCacheListCs', 'rt_cache_list_cs.h'), @('rt_cache.hlsl', 'cache_update_list', 'kRtCacheUpdateListCs', 'rt_cache_update_list_cs.h'), @('rt_cache.hlsl', 'cache_update', 'kRtCacheUpdateCs', 'rt_cache_update_cs.h'))) {   # the radiance cache (F4RHI_GI_CACHE / F4RHI_GI_BOUNCES; rt\rt_cache.cpp)
    $one = @(OneQuery $s[3])
    & $dxc.FullName -nologo -T cs_6_5 -E $s[1] -O3 @one -Vn $s[2] -Fh (Join-Path $rtOut $s[3]) (Join-Path $here ('rt\' + $s[0])) | Out-Null
    if ($LASTEXITCODE) { throw "dxc failed on rt\$($s[0]) $($s[1]) ($LASTEXITCODE)" }
}
$nrdInc = ''; $nrdLink = ''
if ($Nrd) {
    $lib = Join-Path $NrdLib 'NRD.lib'
    if (-not (Test-Path $lib)) { throw "-Nrd: no NRD library at $lib. Build it first with rhi\rt\nrd\build_nrd.ps1 (it needs NVIDIA's MathLib on disk; docs\port\rt_nrd.md)." }
    & (Join-Path $here 'rt\nrd\prepare.ps1') -Out $rtOut -Sdk $NrdSdk -Lib $NrdLib | Out-Null
    $nrdInc = ' /DF4RHI_NRD /I"' + $NrdSdk + '\Include"'; $nrdLink = ' "' + $lib + '"'
}

# DLSS Ray Reconstruction (F4RHI_DLSS_RR; rhi\dlss, docs/port/dlss_rr.md): the guide pass, header into rhi\out\dlss (dlss\f4rr.cpp includes it).
# The feature itself needs the dlssd headers of the NGX SDK; without them (or with -NoRr) the DLL is built with F4RR_OFF and falls back to Super Resolution.
$dlssOut = Join-Path $out 'dlss'; New-Item -ItemType Directory -Force $dlssOut | Out-Null
& $dxc.FullName -nologo -T cs_6_0 -E main -O3 -Vn kRrGuidesCs -Fh (Join-Path $dlssOut 'rr_guides_cs.h') (Join-Path $here 'dlss\rr_guides.hlsl') | Out-Null
if ($LASTEXITCODE) { throw "dxc failed on dlss\rr_guides.hlsl ($LASTEXITCODE)" }
& $dxc.FullName -nologo -T cs_6_0 -E main -O3 -Vn kXessConvertCs -Fh (Join-Path $out 'xess_convert_cs.h') (Join-Path $here 'xess\convert.hlsl') | Out-Null
if ($LASTEXITCODE) { throw "dxc failed on xess\convert.hlsl ($LASTEXITCODE)" }
& $dxc.FullName -nologo -T cs_6_0 -E main -O3 -Vn kFgHudCs -Fh (Join-Path $dlssOut 'fg_hud_cs.h') (Join-Path $here 'dlss\fg_hud.hlsl') | Out-Null
if ($LASTEXITCODE) { throw "dxc failed on dlss\fg_hud.hlsl ($LASTEXITCODE)" }
& $dxc.FullName -nologo -T cs_6_0 -E main -O3 -DMEASURE -Vn kNeutralSeeCs -Fh (Join-Path $dlssOut 'neutral_see_cs.h') (Join-Path $here 'mochi\neutral.hlsl') | Out-Null
if ($LASTEXITCODE) { throw "dxc failed on mochi\neutral.hlsl ($LASTEXITCODE)" }
& $dxc.FullName -nologo -T cs_6_0 -E main -O3 -Vn kNeutralCs -Fh (Join-Path $dlssOut 'neutral_cs.h') (Join-Path $here 'mochi\neutral.hlsl') | Out-Null
if ($LASTEXITCODE) { throw "dxc failed on mochi\neutral.hlsl ($LASTEXITCODE)" }
& $dxc.FullName -nologo -T cs_6_0 -E main -O3 -DFIT -Vn kNrFitCs -Fh (Join-Path $dlssOut 'nr_fit_cs.h') (Join-Path $here 'dlss\nr_blend.hlsl') | Out-Null
if ($LASTEXITCODE) { throw "dxc failed on dlss\nr_blend.hlsl ($LASTEXITCODE)" }
& $dxc.FullName -nologo -T cs_6_0 -E main -O3 -Vn kNrBlendCs -Fh (Join-Path $dlssOut 'nr_blend_cs.h') (Join-Path $here 'dlss\nr_blend.hlsl') | Out-Null
if ($LASTEXITCODE) { throw "dxc failed on dlss\nr_blend.hlsl ($LASTEXITCODE)" }
$rr = $ngx -and (-not $NoRr) -and (Test-Path (Join-Path $Dlss 'include\nvsdk_ngx_helpers_dlssd.h'))
$rrDef = if ($rr) { '' } else { Write-Host 'DLSS Ray Reconstruction left out of this build (F4RR_OFF)'; ' /DF4RR_OFF' }

# feedback occlusion culling (F4RHI_CULL; rhi\cull, docs/port/native_culling.md): compute shaders, headers into rhi\out\cull (cull\f4cull_core.cpp includes them)
$cullOut = Join-Path $out 'cull'; New-Item -ItemType Directory -Force $cullOut | Out-Null
foreach ($s in @(@('cull_hzb.hlsl', 'kCullHzbMip0Cs', 'cull_hzb_mip0_cs.h', 'MIP0'), @('cull_hzb.hlsl', 'kCullHzbDownCs', 'cull_hzb_down_cs.h', 'DOWN'), @('cull_test.hlsl', 'kCullTestCs', 'cull_test_cs.h', 'TEST'))) {
    & $dxc.FullName -nologo -T cs_6_0 -E main -O3 -D $s[3] -Vn $s[1] -Fh (Join-Path $cullOut $s[2]) (Join-Path $here ('cull\' + $s[0])) | Out-Null
    if ($LASTEXITCODE) { throw "dxc failed on cull\$($s[0]) $($s[3]) ($LASTEXITCODE)" }
}

# GGX lighting (F4RHI_GGX): the replacement shaders, compiled with fxc and packed into .local\ggx\table\ggx_table.h, which
# lighting\ggx_hook.cpp includes when it is on the include path. Generated (our own compiled shaders and hashes of the
# game's); .local is ignored by git. -NoGgxTable skips the 20 s step when the table is already there.
$ggxTable = Join-Path (Split-Path -Parent $here) '.local\ggx\table'
if (-not $NoGgxTable -or -not (Test-Path (Join-Path $ggxTable 'ggx_table.h'))) {
    powershell -NoProfile -File (Join-Path $here 'lighting\make_table.ps1') | Out-Null
    if ($LASTEXITCODE) { throw "make_table failed ($LASTEXITCODE)" }
}

# NvAPI (F4RHI_REFLEX, fg\f4reflex.cpp): header and import library from the SDK folder (R620, MIT licence), never copied into the repository.
# Without the folder the DLL builds all the same and F4RHI_REFLEX logs that this build has no NvAPI.
$nv = Test-Path (Join-Path $Nvapi 'nvapi.h'); $nvInc = if ($nv) { ' /DF4REFLEX_NVAPI /I"' + $Nvapi + '"' } else { '' }; $nvLib = if ($nv) { ' "' + $Nvapi + '\amd64\nvapi64.lib"' } else { Write-Host "NvAPI not found at $Nvapi`: F4RHI_REFLEX will report it unavailable"; '' }
$ngxInc = if ($ngx) { ' /I"' + $Dlss + '\include"' } else { ' /DF4DLSS_OFF' }; $ngxLib = if ($ngx) { ' "' + $Dlss + '\lib\Windows_x86_64\x64\nvsdk_ngx_s.lib"' } else { '' }
$dll = $vars + ' && cl /nologo /std:c++17 /O2 /MT /EHsc /bigobj /W4 /LD' + $nvInc + $nrdInc + $rrDef + $ngxInc + $fsrInc + $xessInc + ' /I"' + $ggxTable + '" /I"' + $rtOut + '" /I"' + $cullOut + '" /I"' + $dlssOut + '" "' + $here + '\f4rhi.cpp" "' + $here + '\dlss\f4rr.cpp" "' + $here + '\fsr\f4fsr.cpp" "' + $here + '\xess\f4xess.cpp" "' + $here + '\native\n11.cpp" "' + $here + '\lighting\ggx_hook.cpp" "' + $here + '\rt\rt_passes.cpp" "' + $here + '\rt\rt_nrd.cpp" "' + $here + '\rt\rt_reflect.cpp" "' + $here + '\rt\rt_restir_gi.cpp" "' + $here + '\rt\rt_cache.cpp" "' + $here + '\fg\f4fg.cpp" "' + $here + '\fg\f4reflex.cpp" "' + $here + '\fg\f4xefg.cpp" "' + $here + '\cull\f4cull_core.cpp" /Fo"' + $out + '\\" /Fe"' + $out +
       '\f4rhi.dll" /link /MAP:"' + $out + '\f4rhi.map" /DEBUG:NONE d3d11.lib d3d12.lib dxgi.lib user32.lib advapi32.lib d3dcompiler.lib' + $ngxLib + $nvLib + $nrdLink
cmd /c $dll
if ($LASTEXITCODE) { throw "build failed ($LASTEXITCODE)" }

$test = $vars + ' && cl /nologo /std:c++17 /O2 /MT /EHsc /W3 "' + $here + '\test_harness.cpp" /Fo"' + $out + '\\" /Fe"' + $out +
        '\f4rhi_test.exe" /link /DEBUG:NONE d3d11.lib dxgi.lib user32.lib gdi32.lib'
cmd /c $test
if ($LASTEXITCODE) { throw "test harness build failed ($LASTEXITCODE)" }

if ($ngx) {
Copy-Item (Join-Path $Dlss 'lib\Windows_x86_64\rel\nvngx_dlss.dll') $out -Force   # NVIDIA's DLSS runtime, loaded by NGX
# NVIDIA's DLSS-FG runtime (F4RHI_FG): loaded by NGX from beside Fallout4.exe; devtools\native_run.ps1 copies it there. Never committed.
$dlssg = Join-Path $Dlss 'lib\Windows_x86_64\rel\nvngx_dlssg.dll'; if (Test-Path $dlssg) { Copy-Item $dlssg $out -Force } else { Write-Host 'nvngx_dlssg.dll not in the DLSS SDK folder: F4RHI_FG will report frame generation unavailable' }
# NVIDIA's DLSS Ray Reconstruction runtime (F4RHI_DLSS_RR): loaded by NGX from beside Fallout4.exe; devtools\native_run.ps1 copies it there. Never committed.
$dlssd = Join-Path $Dlss 'lib\Windows_x86_64\rel\nvngx_dlssd.dll'; if ($rr -and (Test-Path $dlssd)) { Copy-Item $dlssd $out -Force } elseif ($rr) { Write-Host 'nvngx_dlssd.dll not in the DLSS SDK folder: F4RHI_DLSS_RR will fall back to Super Resolution' }
}
Get-Item (Join-Path $out 'f4rhi.dll') | Select-Object Name, Length, LastWriteTime
