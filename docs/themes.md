# PS menu themes

A theme is a folder in `ux0:data/ReturnToLauncher/themes/` on the Vita:

```
themes/My theme/
  theme.ini
  icon_resume.png      optional, as are the other two
  icon_quit.png        PNG, at most 128 x 128
  icon_livearea.png
```

The folder's name may have letters, digits, spaces, `-`, `_` and `.`, at most 31 characters. `Full` and `Minimal` are the built-in themes.

Choose a theme in the app: in **Settings**, Cross on **PS menu in games** opens the list, with a picture of each theme. Or with `ps_menu_theme=<folder>` in `config.txt`. It is read each time a game starts, so to try a change, save `theme.ini` and start a game: no restart.

The **[theme designer](https://jimbob4000.github.io/Vita-Return-to-Launcher/designer/)** makes one in your browser: change the settings or drag the parts, see the menu as the Vita draws it in each of its languages, and download the folder as a zip. It opens a theme's zip to change it, too. Nothing leaves your browser. Its text uses your browser's font, so on the Vita text is a little different in width.

Or start from a copy of one of the [example themes](../themes), under a new name. The app updates its own eight, but never one that was changed.

If a launcher's theme can't be used, the one you chose shows; if that can't, a built-in one does, and the log (**View log** in the app) says why. The app's list says it too, where the picture would be.

## For launcher developers

Put a theme in a folder named after your launcher's title ID, such as `themes/MYLAUNCH1/`. It is used for the games your launcher starts, unless the person turned off **Use launcher themes** in the app (`launcher_themes=0`). Other launchers' games use the theme they chose.

Your launcher can install it and keep it up to date:

1. Read `ux0:data/ReturnToLauncher/plugin.ver`, the version of the plugin that last started. Format 1 needs 1.3.0 or newer; with an older one or no file, leave it.
2. No `themes/<your title ID>/theme.ini`: copy your theme.
3. Otherwise read its `version` (none counts as 0). Lower than yours: replace the files. The same or higher: leave it.

Raise `version` whenever you change the theme, or people who have it keep the old one. An update replaces the whole theme, with any changes someone made to it: tell people to copy it to a folder with another name first, and choose that one in the app with **Use launcher themes** off.

Copy the icons first and `theme.ini` last, so a copy that was interrupted is done again. Only write to your own title ID's folder.

Check the plugin's version rather than the installed theme's `format`: that only says what the old theme was written for, and would stop a theme moving to a newer format.

## theme.ini

It starts from the Full menu, so it only needs what it changes:

```ini
format=1
version=1
name=My theme
author=Me

[button:active]
color=#A42CBC
text=#FFFFFF
```

- The screen is 960 x 544; `x=0`, `y=0` is the top left corner. Sizes are in pixels.
- Colours are `#RRGGBB`. Opacity is 0 to 100.
- A line starting with `;` or `#` is a comment, and so is the rest of a line after a space and `;`.
- Text that doesn't fit gets smaller, then ends in "…". Check a long language such as German or Russian.

| At the top | |
|---|---|
| `format` | The theme format it is written for: `1` (Return to Launcher 1.3.0). A theme with a newer format than the plugin knows isn't used. |
| `version` | Your theme's own version: a whole number, 1 or more. Raise it with each change you give out. |
| `name`, `author` | `name` is shown in the app; without it, the folder's name is. |

| `[background]` | |
|---|---|
| `source` | `game` (the paused game) or `color` |
| `color`, `color_bottom` | For `source=color`; with `color_bottom`, a gradient |
| `blur` | 1 to 4; `0`: the game's picture as it is, not blurred. The menu takes longer to open (about 0.2 seconds) and needs more memory: up to 1 MB while it is open, and about 1.2 MB more for a moment as it opens. With less to spare, part of the menu can appear a moment late, or the blurred picture shows |
| `overlay`, `overlay_opacity` | A colour over the game's picture |

| `[panel]` | A shape behind the menu |
|---|---|
| `show` | `1` or `0` |
| `around` | `none`: at `x`, `y`, `width`, `height`. `buttons`: around the buttons, with `padding`, `padding_top`, `padding_bottom` |
| `radius` | Rounded corners |
| `color`, `color_bottom`, `opacity` | With `color_bottom`, a gradient from top to bottom |
| `border`, `border_color`, `border_opacity` | The outline: its width, 0 to 20 |
| `border_color_2`, `border_color_3`, `border_color_bottom`, `border_angle` | A [gradient](#gradients) in the outline |

| `[heading]` | |
|---|---|
| `text` | `game` (the game's name), `paused` ("Game paused"), `none`, or your own words ([languages](#text-in-other-languages)) |
| `x`, `y`, `width`, `align` | `y` is the line the letters stand on. `align`: `left`, `center` or `right` of `x` |
| `size`, `bold`, `color`, `opacity` | `size` 10 to 28 |

| `[game_icon]` | |
|---|---|
| `show`, `x`, `y`, `size`, `radius` | `size` 16 to 128; a `radius` of half the size makes a circle |

| `[buttons]` | All three |
|---|---|
| `direction` | `vertical` or `horizontal` |
| `anchor`, `x`, `y` | `x` is the group's `left`, `center` or `right`; `y` is its top |
| `width_mode` | `fixed` (`width`), `equal` (all as wide as the widest, at least `width`) or `fit` (each as wide as its text) |
| `width`, `height`, `gap`, `padding`, `radius` | |
| `align`, `text_size`, `bold` | `text_size` 10 to 28 |
| `label` | `always`, `active` (only the highlighted button's text) or `none` (needs icons) |
| `label_position`, `label_gap` | `inside` or `below` the button |
| `text_offset_x`, `text_offset_y` | Moves the text, -200 to 200 |

| `[button]` and `[button:active]` | Normal, and highlighted |
|---|---|
| `color`, `color_bottom`, `opacity` | `opacity=0`: no shape |
| `color_2`, `color_3`, `color_angle` | More colours and an angle for the [gradient](#gradients) |
| `text`, `text_opacity` | The text's colour |
| `icon` | The icon's colour; without it, the text's |
| `border`, `border_color`, `border_opacity` | The outline: its width, 0 to 20 |
| `border_color_2`, `border_color_3`, `border_color_bottom`, `border_angle` | A [gradient](#gradients) in the outline |

#### Gradients

A button's colour, and the outline of a button or the panel, can be a gradient of two to four colours:

```ini
[button:active]
color=#3A3A3A
border=4
border_color=#2F6FE0
border_color_2=#E8C8E8
border_color_3=#8FC4F0
border_color_bottom=#2F6FE0
border_angle=30
```

- The colours go in that order: `color`, `color_2`, `color_3`, `color_bottom`. Leave out the ones you don't need.
- The angle is 0 to 359: `0` goes from left to right, `45` to the bottom right, `90` (used without one) from top to bottom, `180` from right to left.
- The panel's own colour and the background only go from top to bottom.
- At an angle, a gradient is drawn in small steps so the menu fits in the Vita's memory: large buttons get fewer steps. Outlines need the least.

| `[icons]` | The buttons' icons |
|---|---|
| `show`, `size`, `gap` | `size` 8 to 64 |
| `position` | `left`, `right` or `above` the text |
| `offset_x`, `offset_y` | Moves the icon |
| `tint` | `color`: the picture's shape in the button's icon colour. `none`: the picture's own colours (big ones with many colours may not fit; the log says so) |

The example themes' icons, and a few more, are in [`designer/icons`](https://github.com/jimbob4000/Vita-Return-to-Launcher/tree/main/designer/icons) as SVGs: open one in the designer as a button's icon.

| `[line.1]` to `[line.4]` | Lines or boxes |
|---|---|
| `x`, `y`, `width`, `height`, `color`, `opacity` | |
| `fade` | How much of each end fades out, 0 to 50 % |
| `reach` | Makes it at least this many pixels longer than the buttons at both ends |

| `[hints]` | The button hints (Confirm, Back) |
|---|---|
| `show`, `x`, `y`, `align`, `size`, `bold`, `color`, `opacity` | `size` 10 to 22 |

| `[button.resume]`, `[button.quit]`, `[button.livearea]` | One button |
|---|---|
| `x`, `y`, `width`, `height` | Places it on its own |
| `text` | Your own text ([languages](#text-in-other-languages)) |

The order is always Resume, Quit, LiveArea, and the font is the Vita's own.

## Text in other languages

The built-in texts are in all 20 of the Vita's languages, so a theme without its own words needs nothing. For your own words, add a line for each language you know:

```ini
[button.quit]
text_en=Back to My Launcher
text_fr=Retour à My Launcher
```

| The theme has | The Vita shows |
|---|---|
| `text_xx` for its language | That |
| Only other languages | The built-in text, in its language |
| `text` too | `text`, where there is no `text_xx` for its language |

Use `text` alone only for what is the same everywhere, such as a name. The heading works the same way (`text_xx` in `[heading]`).

Codes: `da` `de` `en` `es` `fi` `fr` `it` `ja` `ko` `nl` `no` `pl` `pt` `ru` `sv` `tr` `zh_cn` (simplified) `zh_tw` (traditional). `en_gb` and `pt_br` are there too; without them, `en` and `pt` are used. Save the file as UTF-8.
