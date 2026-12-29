# Host screens

The host's screens let the player choose a game, set sound and lights, and see what the machine reports. They take their colors from the cabinet, from the PINBALL logo and from the diorama screen in the boot film. The display therefore reads as part of the machine. Every screen is drawn at the display's 320 × 240 pixels in RGB565. The screen component's [host layer](components/screen.md) holds them in front of the game's layers.

The views in [`firmware/src/host/views/`](../../firmware/src/host/views/) draw the screens as built. The Arcade's Screens tab shows each one with made-up data and leads from screen to screen as the host does. The storyboard below was the first idea they started from.

![The first storyboard of the host's screens](host-screens/storyboard.png)

## Look

### Colors

| Name | Hex | Use | Taken from |
|---|---|---|---|
| night | `#0e061a` | Background of every host screen | Boot film, background of the diorama screen |
| velvet | `#2c0a46` | Tiles, list rows, the background's violet rays | Boot film, violet ray of the diorama screen |
| ray | `#781228` | The background's crimson rays | Boot film, crimson ray of the diorama screen |
| frame | `#c8242f` | Header band, dialog strip, curtain | [`dio-frame.svg`](../../assets/playfield/parts/dio-frame.svg) |
| cabinet | `#b3242d` | Button fill | [`cabinet.svg`](../../assets/playfield/parts/cabinet.svg), the walls |
| shadow | `#5e1016` | Button edge, pressed button | [`cabinet.svg`](../../assets/playfield/parts/cabinet.svg), the shadow |
| gold | `#e8c04a` | Rims, icons, primary button | Logo, the flipper's gold line |
| bulb | `#ffd65a` | Lit marquee bulb, selection | Boot film, lit bulb of the diorama screen |
| bulb off | `#5a3c1e` | Unlit marquee bulb | Boot film, unlit bulb of the diorama screen |
| cream | `#fff4d6` | Text | Logo, cream |
| cyan | `#78ffe6` | Numbers: score, percent, counts | Boot film, score digits of the diorama screen |
| ramp | `#3d82cf` | Sound slider fill | [`ramp-blue.svg`](../../assets/playfield/parts/ramp-blue.svg) |
| board | `#e2c76b` | Light slider fill, star icon | [`cabinet.svg`](../../assets/playfield/parts/cabinet.svg), the playfield board |
| green | `#3fa66b` | Warning light: works | [`cover-left.svg`](../../assets/playfield/parts/cover-left.svg) |
| neon | `#d63a48` | Warning light: failed, fault rim | Logo, the PINBALL neon |
| amber | `#ff9a2e` | The warnings' count | Chosen to stand apart from gold and red |

### Controls

- A touch target is at least 44 × 44 px, about the size of a fingertip. Buttons and rows stand at least 4 px apart.
- A button is a plate with a gold rim, like the score box on the film's diorama screen. Red is the normal button, gold the one the page is for, and violet the way out. A pressed button sinks to the shadow red.
- The header is the diorama frame's red band over a row of small round lamps, the marquee bulbs. Back sits top left. The gear and the menu's close sit top right.
- A control that the flipper buttons focus carries a ring in the bulbs' gold, a thin gap outside its rim. Where the control's parent would cut that ring, as in the header, the ring lies inside the rim.
- A slider has a violet track and a steel ball as its knob. Its fill is ramp blue for sound and board gold for light. A minus and a plus stand beside it, each a step of 5 %.
- A warning light is a marquee bulb: green for a device that works, a green ring for a device that cannot confirm it, red for a failed device, and unlit for a device the machine lacks. A failed device also turns its frame neon red, as the PINBALL tubes.
- A dialog is a night card with the red title strip. It dims the screen behind it, and only its buttons take a touch while it shows. A fault dialog glows neon red.
- Type is English. Archivo Black sets titles and buttons, as the film's MULTIBALL. Montserrat SemiBold sets text at 14 px and never below 12 px, and Montserrat Bold sets a line in bold. JetBrains Mono Bold sets numbers in cyan, as the film's score. Archivo Black, Montserrat and JetBrains Mono are free fonts under the SIL Open Font License. `lv_font_conv` converts them for LVGL.
- Motion stays short. The menu follows the finger in from the right edge and snaps open or back. A finger at the right edge fades in a gold tab that hints at the menu. Pages slide sideways. A game's preview plays once its card has stood a moment in the middle. Toasts drop in from the top, and the toast of a failed device stays longer than that of a device that works again.
- The background is the film's sunburst: rays of crimson and violet that fan out from one point. It turns slowly as in the boot film. A switch in Settings stops it. It stands still while a game runs. The host saves the choice. By default the sunburst turns.
- Tabs stand at the right of the header's band as gold-rimmed pills. The tab shown is gold, and a tab with a new entry behind it carries a lit bulb.
- A rule card is a cream card with a red rim, like the card on a machine's apron. Each line carries a gold dot, the feature in bold red and one sentence below it. The lines carry no numbers, since the features of a card have no order. The info button that opens it is a gold disc with an i.
- A list that scrolls shows that more lies beyond its edge in one of two ways, which its layout file picks with `scroll`. A fade to night with a gold arrow at the list's foot shows that more lies below, and one at its top that more lies above. A thin gold bar at the right edge shows where the list stands and how much more there is.

## Decisions

The host's menu opens only during a game. On the host's pages the [right edge](components/screen.md#touch) belongs to the page.

Sound and lights each run over their full range. The [sounds component](components/sounds.md#volume) keeps music and effects from overdriving the output.

The screen's slider on the Lights page is the exception. At its low end it dims the backlight to 10 %, so the screen stays readable and the slider in reach.

The larger lights adapter is chosen in Service only after a warning, since a smaller adapter switches off or runs hot under the brighter lights. The [lighting driver](drivers/lighting.md#adapter-profile) takes the choice at the next start.

A touch calibration takes effect at once, since the [touch driver](drivers/touch.md#config) maps every read with the edges it holds.

The high scores show the champions only on a tab, since a page that turned by itself took the list away while it was read.

A name an earlier player of the same game took is no choice for the next, since one person plays one player.

A game's options stand on a setup page behind the button beside Play, which offers only the modes picked before a game. The settings stay on the game's page in the menu, since they change the game's default behavior and its details. Play starts the game as it is set up, so a game with defaults starts with one press.

The game choice's card shows the picked modes that differ from the defaults and a small gear where a setting differs, so a changed game shows before it starts. A setting away from its default carries a lit bulb on the game's page in the menu. Reset on the setup page and the button of the defaults on the game's page each show only while something differs.

The best of a setup's list stands on the card as one small line with a trophy. All of a game's lists open from the trophy in the rule card's header without starting the game, one list at a time and the picked setup's first.

Game over carries Games and Play again where the setup keeps no list, since no page of high scores follows to offer them.

Both flipper buttons held move the focus from the ring of the game choice to the buttons below it, and held again back to the ring. A brief press of both counts once both are let go, so a hold never starts a game.

Reading the host's layouts at start-up has a budget of 200 ms. The code of libyaml and of the tree stays in the flash. Moving it into ITCM would shorten the parsing by 23.5 ms and take a further 32 KB of RAM1, which costs more than the start-up time is worth.

Ball sensors are recorded again one at a time. A sensor's readings depend on its place in the order the [IR sensing driver](drivers/ir-sensing.md#build-step) reads them, so a recording keeps that order and leaves every other sensor's values valid. The Arcade sets the order from the values of every sensor. The sensors it moves count as to be recorded again after the restart.
