"""Reconcile shared native definitions reachable from the Rally menu or race."""
from collections import Counter,defaultdict
import hashlib
import json
from pathlib import Path
from rally_f0_native import rally_source
from rally_f0_page_routes import directory, read


# Assign a review responsibility, not semantic equivalence. Pairing individual
# symbols with their direct ingress keeps diagnostic and conditional paths visible.
file_groups={
    'codec and FM device implementation':('common/third_party/dr_mp3.h','common/third_party/dr_wav.h','common/third_party/stb_vorbis.c','common/nuked/opl3.c','common/fmchip.c'),
    'standalone filesystem, content or configuration':('host/port.c','engine/content_profile.h'),
    'audio event, mixing and transport contract':('common/sound.c','common/cdaudio.c','common/music.c'),
    'input sampling and player bindings':('host/controls.c','host/sdl/controls.c','host/sdl/keys.c'),
    'render backend and GPU state contract':('common/glide/glide_metal.m','common/glide/glide_opengl.c','common/glide/render_3dfx.c','common/glide/glide_gpu.c'),
    'geometry, transform and resource contract':('common/scene.c','common/scene.h','common/unr.c','common/mesh.c','common/mesh.h'),
    'pixel and reflection contract':('engine/render_format.h','common/reflection_uv.h','common/series/shadow.h'),
    'body pose contract':('common/series/lean.h',),
    'S2 implementation with caller-dependent selection':('screamer2/s2_draw_glide.c','screamer2/s2_sim.c','screamer2/s2_sim_mem.h'),
}
main_groups={
    'track materials and scene resources':'rally_load_visibility s1_car_ground fade_for lane_work lanes_done layer_wanted mesh_rebase mlb_add mlb_load mlb_read over_ground pal_darker pal_load pal_near path_at path_build path_drape place s2_track_data sky_load sky_ready surface_pick surface_z track_under under_index',
    'reflection, camera and geometry contract':'place_scene_shadow rally_block_view_axes rally_reflection_slide rally_reject_near_face rally_turn_index rally_view_bottom car_reflection_slide draw_object draw_poly draw_poly_view emit_face rally_draw_polygon rally_project_cached rally_project_vertex reflection_profile s2_env_slide shadow_new tilt to_view view_direction view_setup',
    'scene, depth and raster composition':'sr_draw_order glide_order tri_helper_run s1_draw_legacy_scene glide_prepare_target sr_draw_world rally_raster_columns depth_keep frame_clear glide_close glide_fail glide_flush high_blend565 high_fade iceil ifloor material_blends mix pkc_draw pkc_load raster_begin raster_flush raster_job raster_list raster_tri render_frame render_scene s2_blend_make s2_blend_rows s2_dark_make sky_paint tri_helper_get video_y_scale',
    'overlay, page and font services':'s1_champ_darken dash_line hud_load hud_load_format hud_put hud_sprite_draw hud_sprite_px hud_text hud_text_centred s2_angle_between s2_between s2_dark_box s2_half_turn s2_pause_line s2_sprite_centred s2_text s2_text_centred s2_text_wide s2_menu_draw s2_menu_materials s2_menu_mesh s2_menu_scene_load s2_menu_turn text_lines',
    'host presentation and diagnostics':'cfg_save draw_guides rd32 res_name res_started show_color show_palette show_pixel show_pixels host_full_screen host_picture host_picture_place host_picture_put host_present host_title host_window write_ppm_of',
}
def audit():
    units=read('native-call-index-current')['units']
    by_symbol=defaultdict(list)
    for unit,fs in units.items():
        for name in fs:
            by_symbol[name].append(unit)
    incoming=defaultdict(set)
    references=defaultdict(set)
    direct=set()
    defs={}
    for unit,fs in units.items():
        for name,v in fs.items():
            if not v['possible_path_including_bindings']:
                continue
            key=v['source']+'::'+name
            defs[key]=v
            if v['direct_path_from_rally_entry']:
                direct.add(key)
            for callee in set(v['calls']+v['references']):
                cu=unit if callee in fs else by_symbol[callee][0] if len(by_symbol[callee])==1 else None
                if cu:
                    destination=units[cu][callee]['source']+'::'+callee
                    if callee in v['calls']:
                        incoming[destination].add(key)
                    if callee in v['references']:
                        references[destination].add(key)
    group_by_path={p:g for g,paths in file_groups.items() for p in paths}
    group_by_main={n:g for g,names in main_groups.items() for n in names.split()}
    result={}
    for key,v in defs.items():
        path,name=key.split('::')
        file=Path(path)
        if rally_source(path):
            continue
        # A file without an entry came from main.c: its routines are assigned one by one.
        group=group_by_path.get(str(file.relative_to('port/src'))) or group_by_main[name]
        result[key]=dict(group=group,source_line=v['line'],direct_callers=sorted(incoming[key]),
                         address_references=sorted(references[key]),direct_path=key in direct,
                         scope='compiled dependency; branch reachability and original behaviour evaluated per caller')
    paths = sorted({key.split('::')[0] for key in result})
    source_hashes = {p: hashlib.sha256(Path(p).read_bytes()).hexdigest() for p in paths}
    return dict(sources=source_hashes,definitions=result,counts=dict(Counter(r['group'] for r in result.values())))


if __name__=='__main__':
    report=audit()
    (directory/'shared-source-contracts.json').write_text(json.dumps(report,indent=2)+'\n')
    print(len(report['definitions']),len(report['sources']))
    print(report['counts'])
