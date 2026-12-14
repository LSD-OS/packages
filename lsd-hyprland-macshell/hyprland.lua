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
hl.bind("SUPER + Return",       hl.dsp.exec_cmd("kitty"))
hl.bind("SUPER + Q",            hl.dsp.killactive())
hl.bind("SUPER + F",            hl.dsp.fullscreen(0))
hl.bind("SUPER + Shift + Space", hl.dsp.togglefloating())

-- Focus movement
hl.bind("SUPER + Left",         hl.dsp.movefocus("l"))
hl.bind("SUPER + Right",        hl.dsp.movefocus("r"))
hl.bind("SUPER + Up",           hl.dsp.movefocus("u"))
hl.bind("SUPER + Down",         hl.dsp.movefocus("d"))

-- Workspaces 1..9
for i = 1, 9 do
    hl.bind("SUPER + " .. i,           hl.dsp.workspace(i))
    hl.bind("SUPER + Shift + " .. i,   hl.dsp.movetoworkspace(i))
end

-- Mouse move/resize
hl.bindm("SUPER + mouse:272",   hl.dsp.movewindow())
hl.bindm("SUPER + mouse:273",   hl.dsp.resizewindow())

-- Load MacShell (autostart, keybinds, hardware keys, MacLock)
require("macshell")
