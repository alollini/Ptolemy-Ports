/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "Types.r"
resource 'ALRT' (128) {{80, 80, 210, 480}, 128, {OK, visible, silent, OK, visible, silent, OK, visible, silent, OK, visible, silent}, alertPositionMainScreen};
resource 'DITL' (128) {{
    {98, 326, 118, 386}, Button {enabled, "OK"};
    {13, 70, 90, 386}, StaticText {disabled, "^0^1"}}};
resource 'SIZE' (-1) {
    reserved, acceptSuspendResumeEvents, reserved, canBackground, doesActivateOnFGSwitch, backgroundAndForeground, dontGetFrontClicks,
    ignoreChildDiedEvents, is32BitCompatible, notHighLevelEventAware, onlyLocalHLEvents, notStationeryAware, dontUseTextEditServices,
    reserved, reserved, reserved, 600 * 1024, 400 * 1024};
data 'vers' (1) {$"0100 8000 0000 0331 2E30 3331 2E30 2C20 5074 6F6C 656D 792D 506F 7274 73"};
