"""Reconcile original owners, native decisions and the functional review frontier.

Only explicit mappings establish ownership. Edges reached from an anchor
are stored separately, leaving the caller-specific semantic review open.
"""
from collections import Counter, defaultdict, deque
import json
from pathlib import Path
from capstone import CS_GRP_JUMP, CS_GRP_RET
from capstone.x86 import X86_OP_IMM
from rally_f0_page_routes import profiles, directory, read, decode
from rally_f0_requirements import assessment


def measured_sites(name):
    """Original entries with execution evidence or an entire single-instruction body."""
    text=read('local-text')[name]
    assert text['image_sha256']==profiles[name]['image_sha256'] and text['cases']['STRINGS.TXT']['lines']==178
    for role,at in text['entries'].items():
        yield at,'localized text '+role,'verify_rally_local_text.py'
    buffers=read('runtime-buffers')[name]
    assert buffers['image_sha256']==profiles[name]['image_sha256'] and buffers['file_errors']==792 and buffers['guarded_fills']==540
    for role,at in buffers['entries'].items():
        yield at,role.replace('_',' '),'verify_rally_runtime_buffers.py'
    view=read('view-transform')[name]
    assert view['image_sha256']==profiles[name]['image_sha256'] and view['angle_cache_words']==24576
    for role in ('entry','rotation','compose','translate','secondary_cache'):
        yield view[role],'camera transform '+role,'verify_rally_view_transform.py'
    empty=read('empty-returns')[name]
    assert empty['image_sha256']==profiles[name]['image_sha256']
    for at,row in empty['entries'].items():
        assert row['opcode']=='c3'
        yield at,'empty original callback (one near return)','rally_f0_empty_returns.py'
    sound=read('sb16-voice-slots')[name]
    assert sound['image_sha256']==profiles[name]['image_sha256'] and sound['allocated']==32
    for role in ('game','lookup','stop','play','frequency','gain'):
        yield sound[role],'SB16 '+role+' voice service','verify_rally_voice_slots.py'
    routes=read('archive-selection')[name]
    assert routes['selectors']==16 and routes['member_requests']==48
    yield routes['setter'],'select scene object and world archives','verify_rally_archive_selection.py'
    yield routes['unr_reader'],'request the UNR world from the selected archive','verify_rally_archive_selection.py'
    files=read('archive-members')[name]
    assert files['image_sha256']==profiles[name]['image_sha256'] and files['cases']['retail']>=75
    for role,entry in files['entries'].items():
        yield entry,'DAT '+role,'verify_rally_archive_members.py'
    records=read('object-records')[name]
    for label,record in records['records'].items():
        assert record['defaults'] and record['size'] > 0
        yield record['constructor'],label+' constructor','rally_f0_object_records.py'
    yield records['array'],'Watcom array construction through record descriptor','rally_f0_object_records.py'
    clocks=read('original-clocks')[name]
    assert clocks['image_sha256']==profiles[name]['image_sha256']
    for label in ('menu','race'):
        assert clocks[label]['traces']
        yield clocks[label]['entry'],label+' clock and delta sampling','rally_f0_clocks.py'
    ambient=read('ambient-slots')[name]
    assert len(ambient['tracks'])==7
    yield ambient['first'],'ambient PTH destination slot selection','rally_f0_ambient_slots.py'
    viewport=read('../rally-f5/ranked-glass/textured/viewport')[name]
    for kind in ('textured','flat'):
        assert viewport[kind]
        yield viewport[kind+'_entry'],f'{kind} viewport intersections','verify_rally_screen_clip.py'
    cd=read('cd-repeat')[name]
    assert cd['cases']==768 and cd['restarts']==6
    yield cd['entry'],'CD playback status and repeat poll','verify_rally_cd_repeat.py'
    driver=read('cd-packets')[name]
    assert driver['image_sha256']==profiles[name]['image_sha256'] and driver['play_cases']==1188
    for role,entry in driver['entries'].items():
        yield entry,'MSCDEX '+role,'verify_rally_cd_packets.py'
    runtime=read('runtime-services')[name]
    assert runtime['key_cases']==130 and runtime['random_cases']==384 and runtime['clear_cases']==125
    yield runtime['clear_key'],'consume four live keyboard scan bytes before the next snapshot','verify_rally_runtime_services.py'
    for key,role in [('keyboard','snapshot of 128 keyboard scan codes'),('getter','shared random-state word'),
                     ('setter','set program random seed'),('generator','Watcom random generator')]:
        yield runtime[key],role,'verify_rally_runtime_services.py'
    candidates=read('dynamic-lists')[name]
    assert candidates['rows']==1791 and candidates['submitted']==305
    yield candidates['entry'],'dynamic actor list before projection','verify_rally_dynamic_list.py'
    assert candidates['static_cases']==720
    for layer,site in zip((1,0),candidates['static_layers'],strict=True):
        yield site,f'MMP layer {layer} distance key','verify_rally_dynamic_list.py'
    slots=read('scene-slot-services')[name]
    assert slots['image_sha256']==profiles[name]['image_sha256'] and slots['individual_slots']==200
    for role,entry in slots['entries'].items():
        yield entry,'scene actor '+role,'verify_rally_scene_slots.py'
    angles=read('angle-helpers')[name]
    assert angles['look_cases']==760
    yield angles['look'],'camera heading and pitch from world coordinates','verify_rally_angle_helpers.py'
    cross=read('../scope-reconciliation/camera-modes-cross-original')
    if name=='s2':
        assert cross['image_sha256'][name]==profiles[name]['image_sha256']
        for role,helper in cross['helpers'].items():
            assert helper['cases'] and helper['vehicle_state_preserved']
            yield helper['s2_entry'],role,'verify_series_camera_modes.py'
    else:
        assert angles['look_exact']==angles['look_cases'] and angles['turn_cases']==355 and angles['ease_cases']==1420
        yield angles['turn'],'signed angular difference','verify_rally_angle_helpers.py'
        yield angles['ease'],'interpolate stored angle by easing row','verify_rally_angle_helpers.py'
        cameras=read('../scope-reconciliation/camera-variants')['variants'][name]
        assert cameras['image_sha256']==profiles[name]['image_sha256']
        for helper in cameras['helpers']:
            assert helper['cases'] and helper['exact']==helper['cases']
            yield helper['entry'],helper['role'],'verify_rally_camera_variants.py'
    if name=='s2':
        return
    def equivalent(start):
        if name=='rally':
            return start
        return read('callback-closure/rally--'+name+'-bodies')['matches'][start]['target']
    pause=read('pause-selection')[name]
    assert pause['image_sha256']==profiles[name]['image_sha256'] and pause['gain_updates']==1425
    yield pause['entry'],'in-race pause selection and effects gain','verify_rally_pause.py'
    yield equivalent('0xa8da0'),'step effects master volume toward a target','verify_rally_pause.py'
    results=read('../rally-f5/race-sound/results-gain')[name]
    assert len(results)==4 and all(count==1500 for count in results.values())
    for entry in results:
        yield entry,'fade effects gain on the result page','verify_rally_result_gain.py'
    key='STARTL' if name=='rally' else name
    for results,proof,measured,script,sites in [
        ('../rally-f3/random-sparks/results','reference_image_sha256','emit_cases','verify_rally_particles.py',
         [('0x23378','emit contact sparks'),('0x24c5c','advance contact sparks')]),
        ('../rally-f4/champ-contact-827/sweeps/results','reference_image_sha256','hits','verify_rally_collision_sweep.py',
         [('0x18408','apply impact damage'),('0x1f484','swept vehicle contact')]),
        ('../rally-f3/separation/results','image_sha256','counts','verify_rally_collision_separate.py',
         [('0x1e5d8','vehicle pair broad phase and separation')]),
        ('../rally-f3/spring-integration/walls/results','reference_image_sha256','contacts','verify_rally_walls.py',
         [('0x221e0','resolve contact with track walls')]),
        ('world-original-native','image_sha256','tracks','verify_rally_world.py',
         [('0x21b00','ground and road surface query'),('0x22bfc','wall query')]),
        ('instrument-native-geometry','image_sha256','time_string_cases','verify_rally_instrument_geometry.py',
         [('0x2f538','format a race clock for the HUD')])]:
        group=read(results)
        rows=group.get('profiles',group)
        measured_row=rows.get(name,rows.get(key))
        assert measured_row[proof]==profiles[name]['image_sha256'] and measured_row[measured]
        for pc,role in sites:
            yield equivalent(pc),role,script
    smoke=read('../rally-f5/smoke-views/routines/results')['profiles'][key]
    assert smoke['sha256']==profiles[name]['image_sha256'] and smoke['published_poses']==2000
    yield smoke['emit'],'tyre smoke emission','verify_rally_smoke.py'
    yield smoke['advance'],'advance tyre smoke and publish pose','verify_rally_smoke.py'
    spring=read('../rally-f3/spring-tail')[name]
    assert spring['image_sha256']==profiles[name]['image_sha256'] and spring['cases']==126
    yield spring['spring'],'wheel spring integration with original track tail','verify_rally_spring_tail.py'
    camera=read('../rally-f2/camera-initial')[name]
    assert camera['image_sha256']==profiles[name]['image_sha256'] and camera['cases']==110 and camera['follow_cases']==144
    for key in ('validation','battle','selection','follow_entry'):
        yield camera[key],'initial camera '+key,'verify_rally_initial_camera.py'
    # Each entry below was executed with its edition's original data or clock.
    for source,key,measure,role,fixture in [
        ('rally-f2/direction-signs/routines','entry','cases','track direction sign','verify_rally_directions.py'),
        ('rally-f2/free-sectors/routines','start','draws','free-sector race display','verify_rally_free_sectors.py'),
        ('rally-f2/free-sectors/routines','split','frames','free-sector split crossing','verify_rally_free_sectors.py'),
        ('rally-f2/battle-views/original','entry','cases','Battle viewport split','verify_rally_battle_views.py'),
        ('rally-f2/setup-draw','entry','draw_lists','setup page draw list','verify_rally_setup_draw.py'),
        ('rally-f2/cars/motion','callback','steps','rotate models in car selection','verify_rally_car_motion.py'),
        ('rally-f3/champ-interrupt/roster','start','cases','championship starting roster','verify_rally_champ_roster.py'),
        ('rally-f3/champ-interrupt/abort-scoring','report_branch','cases','championship scoring on abandon','verify_rally_champ_abort.py'),
        ('rally-f4/arcade-after-attack-fields','entry','cases','Arcade descriptor after Time Attack','verify_rally_arcade_descriptor.py'),
        ('rally-f4/champ-setup','entry','cases','championship setup inheritance','verify_rally_champ_setup.py')]:
        record=read('../'+source)[name]
        assert record[measure] and Path('tools',fixture).is_file()
        yield record[key],role,fixture
    edition={'rally':'STARTL','rally-3dfx':'STRT3FX'}.get(name,name)
    terminal=read('../rally-f2/terminal-clear/'+edition+'/terminal')
    assert all(p['nonblack_words']==0 for p in terminal['presentations'][-1])
    for key,role in [('entry','menu terminal black frame'),('fill','terminal pixel fill'),
                     ('shade','menu terminal shade'),('presenter','DOS menu presentation')]:
        yield terminal[key],role,'capture_rally_menu_fades.py'
    material=read('material-selectors')['profiles'][name]['initial_dispatch']
    extents=read('../rally-f5/ranked-glass/textured/extents')['polygons'][name]
    for kind, samples in extents.items():
        assert samples>0
        yield material[kind][0],f'packed face extents, material {kind}','verify_rally_projected_height.py'
    near=read('../rally-f5/ranked-glass/textured/all-materials')[name]
    for kind,data in near.items():
        assert data['cases']==data['accepted']+data['rejected'] and data['accepted']>0
        yield data['entry'],f'near-plane intersections, material {kind}','verify_rally_textured_clip.py'
    far=read('../rally-f5/ranked-glass/textured/far')[name]
    for kind,data in far.items():
        assert data['cases'] and data['crossings']
        yield data['entry'],f'far-plane intersections, material {kind}','verify_rally_far_clip.py'
    nav=read('../rally-f5/controls/navigation')[name]
    assert nav['polls'] and nav['new_commands']
    yield nav['entry'],'menu key latch and command dispatch','verify_rally_navigation_mask.py'
    yield nav['binding_reader'],'menu controller binding reader','verify_rally_navigation_mask.py'
    tables=read('../rally-f2/fades/routines')[name]
    if tables['table_entries']==8192:
        yield tables['colour_setter'],'RGB565 fade tables for the software menu','verify_rally_menu_fades.py'
    for role, stages in tables['pages'].items():
        for phase in stages:
            assert phase['samples']>0
            yield phase['accumulate'],f'menu fade, STARTL callback {role}, rate {phase["rate"]}','verify_rally_menu_fades.py'
    cue=read('../rally-f5/race-sound/garage-cues')[name]
    assert cue['cases'] and cue['image']==profiles[name]['image_sha256']
    yield cue['entry'],'garage key and sound selection','verify_rally_garage_audio.py'


def page_owner(name,site,role,fixture):
    # Five measured instructions fall outside Ghidra's exported body ranges.
    # Trace direct branches from the callback identified by the original page
    # table. Do not follow calls, indirect jumps or another page's entry.
    if fixture=='verify_rally_garage_audio.py':
        key='0x31ff4'
    elif fixture=='verify_rally_menu_fades.py':
        key=role.split('callback ')[1].split(',')[0]
    else:
        return None
    pages=read('menu-slot-variants')[name]['page_pointer_correspondences']
    entry=int(pages[key]['entry'],16)
    stop={int(row['entry'],16) for row in pages.values() if row.get('entry')}
    image=Path(profiles[name]['image']).read_bytes()
    target=int(site,16)
    queue=deque([(entry,0)])
    seen=set()
    while queue:
        pc,hops=queue.popleft()
        if pc==target:
            return hex(entry),hops
        if pc in seen or pc!=entry and pc in stop or not 0<=pc<len(image):
            continue
        seen.add(pc)
        ins=next(decode.disasm(image[pc:pc+15],pc),None)
        if ins is None or ins.group(CS_GRP_RET):
            continue
        if ins.group(CS_GRP_JUMP):
            if ins.operands[0].type==X86_OP_IMM:
                queue.append((ins.operands[0].imm,hops+1))
            if ins.mnemonic=='jmp':
                continue
        queue.append((pc+ins.size,hops+1))
    return None


def cover(name, register, native, manifest):
    graph = read('callback-closure/'+name+'-discovery')['owners']
    rows = read('callback-closure/'+name+'-functions')
    addresses = {r['entry']:r for r in rows}
    def entries(at):
        if at in addresses:
            return [at]
        n = int(at,16)
        return [r['entry'] for r in rows if any(int(s['start'],16)<=n<=int(s['end'],16) for s in r['body_ranges'])]
    direct = defaultdict(set)
    tentative = defaultdict(set)
    local = defaultdict(set)
    original = defaultdict(set)
    game_families = defaultdict(set)
    for key, variants in register.items():
        mapped=variants[name]
        if mapped.get('at') and mapped.get('evidence')!='complete rebased owner body':
            for e in entries(mapped['at']):
                direct[e].add(key)
        elif mapped.get('candidate_owner'):
            tentative[mapped['candidate_owner']].add(key)
    for row in manifest:
        role=row['role'].split(' [')[0]
        build=row.get('reference_build','rally_italian_software')
        at=row.get('s2_reference_entry') if name=='s2' else row['rally_entry'] if build==profiles[name]['reference_build'] else None
        if isinstance(at,str) and at.startswith('0x') and at[2:].isalnum():
            for e in entries(at):
                original[e].add(role)
    # Native classifications are group-level and explicitly point to STARTL.
    if name=='rally':
        for group in native:
            for at in group['startl_anchors']:
                if at.startswith('0x'):
                    for e in entries(at):
                        local[e].add((group['source'],group['action']))
    for role,r in read('game-routes')[name].items():
        for e in entries(r['entry']):
            game_families[e].add(role)
    for pc,r in read('record-callbacks')[name].items():
        for e in entries(pc):
            original[e].add(r['family'])
    for e,services in read('host-service-owners')[name].items():
        for service in services:
            original[e].add(service['role'])
    measured=defaultdict(list)
    unresolved=[]
    for site,role,fixture in measured_sites(name):
        candidates=entries(site)
        record=dict(at=site,role=role,fixture=fixture)
        if not candidates:
            traced=page_owner(name,site,role,fixture)
            if traced and traced[0] in addresses:
                candidates=[traced[0]]
                record['page_path_instructions']=traced[1]
        if len(candidates)==1:
            owner=candidates[0]
            measured[owner].append(record)
            original[owner].add(role)
        else:
            unresolved.append(dict(**record,candidate_owners=candidates))
    known={e for e,g in graph.items() if direct[e] or original[e] or local[e] or game_families[e] or g['original_roles']}
    # Measure how far each owner is from an identified player-facing obligation.
    # Keep every phase, since a codec or runtime helper can serve more than one.
    parents=defaultdict(set)
    for e,g in graph.items():
        for dep in g['dependencies']:
            parents[dep].add(e)
    distance={}
    for phase in ('F1','F2','F3','F4','F5'):
        roots={e for e in direct if any(k.startswith(phase+'.') for k in direct[e])}
        hops={e:0 for e in roots}
        queue=deque(sorted(roots))
        while queue:
            e=queue.popleft()
            for target in graph[e]['dependencies']:
                if target not in hops:
                    hops[target]=hops[e]+1
                    queue.append(target)
        distance[phase]=hops
    summary=Counter()
    owners={}
    for e,g in graph.items():
        phases={phase:hops[e] for phase,hops in distance.items() if e in hops}
        directly=sorted(parents[e]&known)
        if e in known:
            state='documented role or disposition'
        elif directly:
            state='unattributed direct dependency'
        elif phases:
            state='unattributed transitive dependency'
        else:
            state='outside named requirement paths'
        summary[state]+=1
        owners[e]=dict(scope=state,behaviours=sorted(direct[e]),candidate_behaviours=sorted(tentative[e]),
                       roles=sorted(original[e]|game_families[e]|set(g['original_roles'])),
                       native_groups=sorted(local[e]),measured_sites=measured[e],named_callers=directly,minimum_calls_from_phase=phases,
                       possible_crt_path=g['candidate_path_from_crt'])
    assert sum(summary.values())==len(rows)
    return dict(image_sha256=profiles[name]['image_sha256'],summary=summary,owners=owners,unresolved_measured_sites=unresolved)


if __name__=='__main__':
    reg=read('requirement-coverage')
    manifest=json.loads((assessment/'rally_routine_manifest.json').read_text())['routines']
    groups=json.loads((assessment/'SCREAMER_RALLY_NATIVE_DECISIONS.json').read_text())['groups']
    for name in profiles:
        summary=cover(name,reg['original_addresses'],groups,manifest)
        (directory/'callback-closure'/(name+'-coverage.json')).write_text(json.dumps(summary,indent=2)+'\n')
        print(name,dict(summary['summary']),flush=True)
