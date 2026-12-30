"""Run AFW timing, delivery, pose, layer, row, depth-extent and color-footprint checks without a VR session."""
from pathlib import Path
import argparse
import os
import subprocess
import sys

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler', required=True, type=Path)
p.add_argument('--output', type=Path)
args = p.parse_args()
root = Path(__file__).resolve().parents[1]
out = (args.output or root / 'build/afw-row-checks').resolve()
out.mkdir(parents=True, exist_ok=True)
source = (root / 'mod/src/xrafw.h').read_text()
start = source.index('static const char kSrc[] =')
end = source.index(';', source.index('#include "xrafw3.inc"')) + 1
shader = source[start:end].replace('#include "xrafw3.inc"',
    f'#include "{(root / "mod/src/xrafw3.inc").as_posix()}"')
for name in ('shader_initializer.inc', 'shader_baseline.inc'):
    (out / name).write_text(shader)
env = dict(os.environ, TEMP=str(out), TMP=str(out),
           AFW_DISABLED=str(sum(1 << i for i in (18, 19, 20, 21, 27))))
for name in ('afw_fixed_eye_test', 'afw_motion_test', 'afw_pose_signal_test', 'afw_sheath_test',
             'afw_mask_test', 'afw_depth_repeat_test', 'afw_layer_startup_test',
             'afw_capture_attribution_test', 'afw_batch_counter_test', 'afw_prewarm_test',
             'afw_status_test'):
    subprocess.run([sys.executable, str(root / 'tools' / (name + '.py')),
                    '--compiler', str(args.compiler.resolve()), '--output', str(out / name)],
                   check=True, env=env)
for name in ('afw_pacing_test', 'afw_ticket_pair_test', 'afw_late_pick_test',
             'afw_layer_lease_test', 'afw_layer_view_test', 'afw_trace_test', 'afw_hdr_gpu_test', 'pair_hdr_gpu_test',
             'afw_live_policy_test', 'afw_shader_variant_test', 'afw_near_attachment_test',
             'afw_grip_slide_test', 'afw_settled_wrap_test', 'afw_thin_blade_test', 'afw_delayed_wave_test',
             'afw_clipped_sheet_test', 'afw_low_hilt_test', 'afw_shoulder_light_test',
             'afw_clipped_shoulder_test', 'afw_collar_pitch_test', 'afw_faint_detail_test', 'afw_hip_depth_test',
             'afw_sleeve_material_test', 'afw_steel_lighting_test', 'afw_still_plate_test',
             'afw_canopy_phase_test', 'afw_fire_test', 'afw_sky_cutout_test',
             'afw_sleeve_rim_test', 'afw_steel_boundary_test', 'afw_world_rim_test',
             'afw_moving_material_test', 'afw_phase_vote_test', 'afw_quiet_arm_test',
             'afw_blade_fill_test',
             'afw_grip_occlusion_test',
             'afw_deferred_body_test',
             'afw_steel_coverage_test', 'afw_settled_steel_test',
             'afw_steel_facet_test', 'afw_moving_steel_test',
             "afw_epipolar_guard_test", "afw_grid_test", "afw_source_rim_test", "afw_bar_test", 'afw_subpixel_phase_test',
             'afw_seed_row_test', 'afw_row_gpu_test',
             'afw_depth_extent_gpu_test', 'afw_footprint_gpu_test'):
    exe = out / (name + '.exe')
    command = [str(args.compiler.resolve()), '-std=c++17', '-O2', '-static',
               '-I' + str(out), '-I' + str(root / 'mod/src'),
               str(root / 'tools' / (name + '.cpp')), '-o', str(exe)]
    if name in ('afw_trace_test', 'afw_hdr_gpu_test', 'pair_hdr_gpu_test'):
        command += ['-fno-exceptions', '-fno-rtti', '-I' + str(root / 'deps/openxr/include'),
                    '-ld3d12', '-ldxgi', '-ldxguid', '-luuid', '-lshell32', '-ladvapi32', '-lgdi32', '-lgdiplus']
    elif name.endswith('gpu_test'):
        command += ['-ld3d11', '-ld3dcompiler']
    subprocess.run(command, check=True, env=env)
    subprocess.run([str(exe)], check=True, env=env)
