/* Montserrat Medium (OFL-1.1) and the few Material Icons (Apache-2.0) glyphs picked by tools/icons.py */
    .section .rodata.fonts, "a"
    .balign 4
    .global font_text, font_text_end, font_icons, font_icons_end
font_text:
    .incbin "Montserrat-Medium.ttf"
font_text_end:
    .balign 4
font_icons:
    .incbin "icons.ttf"
font_icons_end:
    .balign 4
