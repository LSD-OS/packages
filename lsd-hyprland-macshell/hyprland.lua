-- LSD_OS default Hyprland (Lua) configuration for the MacShell profile

hl.config({
    general = {
        gaps_in = 5,
        gaps_out = 10,
        border_size = 1,
        layout = "dwindle",
    },
    decoration = {
        rounding = 12,
        blur = {
            enabled = true,
            size = 8,
            passes = 3,
        },
    },
    misc = {
        force_default_wallpaper = 0,
        disable_hyprland_logo = true,
        allow_session_lock_restore = true,
    },
    input = {
        kb_layout = "br,us",
        follow_mouse = 1,
        touchpad = {
            natural_scroll = true,
        },
    },
})

-- Liquid Glass layer rules for MacShell surfaces
hl.layer_rule({ name = "macdock",  match = { namespace = "macdock"  }, blur = true, ignore_alpha = 0.2,  no_anim = true })
hl.layer_rule({ name = "macspot",  match = { namespace = "macspot"  }, blur = true, ignore_alpha = 0.05, no_anim = true })
hl.layer_rule({ name = "macbarbg", match = { namespace = "macbarbg" }, blur = true, ignore_alpha = 0.05, no_anim = true })
hl.layer_rule({ name = "macshot",  match = { namespace = "macshot"  }, no_anim = true })

-- Core window and session bindings
hl.bind("SUPER + Return",        hl.dsp.exec_cmd("kitty"))
hl.bind("SUPER + Q",             hl.dsp.window.close())
hl.bind("SUPER + F",             hl.dsp.window.fullscreen({ mode = "fullscreen", action = "toggle" }))
hl.bind("SUPER + SHIFT + Space", hl.dsp.window.float({ action = "toggle" }))

-- Focus movement
hl.bind("SUPER + left",          hl.dsp.focus({ direction = "left" }))
hl.bind("SUPER + right",         hl.dsp.focus({ direction = "right" }))
hl.bind("SUPER + up",            hl.dsp.focus({ direction = "up" }))
hl.bind("SUPER + down",          hl.dsp.focus({ direction = "down" }))

-- Workspaces 1..9
for i = 1, 9 do
    hl.bind("SUPER + " .. i,          hl.dsp.focus({ workspace = i }))
    hl.bind("SUPER + SHIFT + " .. i,  hl.dsp.window.move({ workspace = i }))
end

-- Mouse move/resize
hl.bind("SUPER + mouse:272",     hl.dsp.window.drag(),   { mouse = true })
hl.bind("SUPER + mouse:273",     hl.dsp.window.resize(), { mouse = true })

-- Load MacShell (autostart, keybinds, hardware keys, MacLock)
require("macshell")
