"""Hook table for tools/recompile.py: guest address -> handwritten C function (src/hooks/*.c).

The generated code calls `uint32_t fn(uint32_t eip)` right before the instruction at that address runs.
Return value: 0 = run the instruction normally, 1 = skip it (continue with the next instruction),
anything else = continue at that guest address. A hook must never return its own address.
After changing this table, regenerate gen/ (py -3 tools/recompile.py <WORM.EXE> gen).
"""

HOOKS = {
    # ---- widescreen (src/hooks/widescreen.c) ----
    0x412507: 'ws_early_spawn',
    0x412512: 'ws_early_spawn',
    0x4126e8: 'ws_early_spawn',
    0x4126f3: 'ws_early_spawn',
    0x436a03: 'ws_object_area',
    0x436a26: 'ws_object_area',
    0x430b8f: 'ws_backdrop_scroll',
    0x43b887: 'ws_frame_camera',     # sub_43b648: camera copies are ready
    0x43b8a5: 'ws_frame_cull',
    0x43b948: 'ws_backdrop_sides',
    0x437d0b: 'ws_pete_sky',
    0x437965: 'ws_plane_columns',
    0x437b05: 'ws_plane_columns',
    0x437d71: 'ws_plane_columns',
    0x437e2c: 'ws_plane_columns',
    0x437fb5: 'ws_plane_columns',
    0x4379d3: 'ws_plane_row_advance',
    0x437b5c: 'ws_plane_row_advance',
    0x437daf: 'ws_plane_row_advance',
    0x437e83: 'ws_plane_row_advance',
    0x437fea: 'ws_plane_row_advance',
    0x4380d2: 'ws_plane_row_advance',
    0x4381d4: 'ws_plane_row_advance',
    0x4382ca: 'ws_plane_row_advance',
    0x43839e: 'ws_plane_row_advance',
    0x43844e: 'ws_plane_row_advance',
    0x438505: 'ws_plane_row_advance',
    0x4385ab: 'ws_plane_row_advance',
    0x438653: 'ws_plane_row_advance',
    0x437757: 'ws_front_reset',
    0x43797f: 'ws_front_push',
    0x437d85: 'ws_front_push',
    0x437fc8: 'ws_front_push',
    0x437236: 'ws_front_pop',
    0x437f07: 'ws_map_stride',
    0x437f14: 'ws_map_clamp',
    0x437c80: 'ws_liquid_line',
    0x436108: 'ws_fill_line',
    0x437856: 'ws_fill_line',
    0x432cbe: 'ws_hud_sprite',
    0x432cfd: 'ws_sprite_place',
    0x432e09: 'ws_sprite_place',
    0x432f15: 'ws_sprite_place',
    0x433010: 'ws_sprite_place',
    0x432d6c: 'ws_sprite_blit',
    0x432e72: 'ws_sprite_blit',
    0x432f7e: 'ws_sprite_blit',
    0x433079: 'ws_sprite_blit',
    0x42f510: 'ws_text_glyph',
    0x42da07: 'lang_ending',         # src/hooks/text_lang.c: credits
    0x42daa6: 'lang_ending',         # the long ending
    0x416652: 'lang_title',          # level names and short messages
    0x43a1fd: 'sprite_text',         # src/hooks/sprite_text.c: CONTINUE sign, RUN HERE
    0x43c647: 'sprite_sign',
    0x43d67e: 'sprite_sign',
    0x43d1d3: 'sprite_sign',
    0x43ccd3: 'sprite_sign',
    0x43ce64: 'sprite_sign',
    0x43a9e4: 'picture_text',        # src/hooks/picture_text.c: GAME OVER ...
    0x43ba0c: 'ws_centre_text',      # "DEMONSTRATION"
    0x43ba49: 'ws_centre_text',      # "PAUSED"
    0x437c1f: 'fix_snot_zero_rows',  # src/hooks/fixes.c: crash in Snot a Problem
    0x437750: 'dbg_poke',            # src/hooks/debug.c: RC_POKE
    0x4118f8: 'dbg_level_end',       # src/hooks/debug.c: RC_TOUR, RC_DIE
    0x413f3b: 'dbg_still',           # RC_SWEEP: no camera following, no Jim
    0x410717: 'dbg_still',
    0x411ab2: 'dbg_still',
    0x411aab: 'dbg_still',
    0x41124b: 'dbg_still',
    0x40fd93: 'dbg_still',
    0x4100c7: 'dbg_still',
    0x412af1: 'dbg_still',
    0x412bf8: 'dbg_still',
    0x43b648: 'dbg_frame',           # src/hooks/debug.c: once per frame
    0x43a45c: 'progress_level_load',      # continue (src/hooks/progress.c), then RC_START_LEVEL
    0x434ad6: 'progress_level_start',     # every level start: save, or put a save back
    0x432b18: 'title_loop',               # start menu on the title screen (src/hooks/title.c)
    0x408b12: 'no_dispdib',          # src/hooks/startup.c: no "missing dispdib.dll" message, always the windowed path
}

# Addresses hooks continue at that are not jump targets in the original code
HOOK_TARGETS = [0x432a54, 0x437246, 0x437990, 0x437d96, 0x437fd9]
