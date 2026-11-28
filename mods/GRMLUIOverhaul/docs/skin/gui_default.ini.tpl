-- GRMLUIOverhaul generated gui/default.ini
-- DO NOT EDIT MANUALLY — regenerate via build_skin.py

$FONT font1 Arial 14 NORMAL

$TEXT
FONT 0 0 font1 {{TEXT_COLOR_NORMAL}} {{TEXT_COLOR_SHADOW}} {{TEXT_COLOR_NORMAL}} {{TEXT_COLOR_SHADOW}}

$BUTTON
SIZE 100 20
FONT 0 0 font1 {{BUTTON_TEXT}} 0 {{BUTTON_BG_HOVER}} 0
TEXTUREON gui/default/button.dds {{BUTTON_TEXT}}
TEXTUREOFF gui/default/button.dds {{BUTTON_BG_NORMAL}}

$CHECKBOX
SIZE 20 20
FONT 0 0 font1 {{TEXT_COLOR_NORMAL}} {{TEXT_COLOR_SHADOW}} {{TEXT_COLOR_NORMAL}} {{TEXT_COLOR_SHADOW}}
TEXTUREON gui/default/checkbox_on.dds {{CHECKBOX_BORDER_ON}}
TEXTUREOFF gui/default/checkbox_off.dds {{CHECKBOX_BORDER_OFF}}

$RADIO
SIZE 20 20
FONT 0 0 font1 {{TEXT_COLOR_NORMAL}} {{TEXT_COLOR_SHADOW}} {{TEXT_COLOR_NORMAL}} {{TEXT_COLOR_SHADOW}}
TEXTUREON gui/default/radiobutton_on.dds {{CHECKBOX_BORDER_ON}}
TEXTUREOFF gui/default/radiobutton_off.dds {{CHECKBOX_BORDER_OFF}}

$TEXTBOX
SIZE 120 20
FONT 0 0 font1 {{TEXT_COLOR_NORMAL}} 0 {{TEXTBOX_BORDER}} 0
TEXTUREON gui/default/textbox.dds {{TEXT_COLOR_NORMAL}}
TEXTUREOFF gui/default/textbox.dds {{TEXTBOX_BORDER}}

$SLIDER
SIZE 18 120 5
FONT 0 0 font1 {{TEXT_COLOR_NORMAL}} {{TEXT_COLOR_SHADOW}} {{TEXT_COLOR_NORMAL}} {{TEXT_COLOR_SHADOW}}
TEXTURE1 gui/default/slider.dds {{TEXT_COLOR_NORMAL}}
TEXTURE2 gui/default/sliderpoint.dds {{SLIDER_GRAB}}

$COMBO
SIZE 120 20 120 18
FONT 0 0 font1 {{TEXT_COLOR_NORMAL}} 0 {{COMBO_BORDER}} 0
TEXTUREMAIN gui/default/textbox.dds {{TEXT_COLOR_NORMAL}}
TEXTUREPOINT gui/default/combopoint.dds {{COMBO_BORDER}}
TEXTUREARROW gui/default/comboarrow.dds
TEXTURESLIDERBACK gui/default/comboslider.dds
TEXTURECONTROL gui/default/combocontrol.dds
TEXTUREDROPBOX gui/default/combodrop.dds
TEXTURESELECTOR gui/default/white.dds {{WHITE_TEXTURE}}

$SELECTOR
SIZE 120 160 18
FONT 0 0 font1 {{TEXT_COLOR_NORMAL}} 0 {{COMBO_DROPDOWN_BORDER}} 0
TEXTUREMAIN gui/default/combodrop.dds {{TEXT_COLOR_NORMAL}}
TEXTUREARROW gui/default/comboarrow.dds {{COMBO_DROPDOWN_BORDER}}
TEXTURESLIDERBACK gui/default/comboslider.dds
TEXTURECONTROL gui/default/combocontrol.dds
TEXTURESELECTOR gui/default/white.dds {{WHITE_TEXTURE}}

$END