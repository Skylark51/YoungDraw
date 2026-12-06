#pragma once
#include "win_editor.h"

namespace yd::editor {
extern int reactionArrowHead;
extern bool partialTripleBond;
int stereoBondIcon();
void toggleStereoBondTool();
enum class RingTemplate {Triangle=3,Square=4,Pentagon=5,Hexagon=6,Heptagon=7,Benzene=8,Chair=9};
extern RingTemplate selectedRingTemplate;
void selectRingTemplate(RingTemplate value);
const wchar_t* ringTemplateName();
int selectedRingSides();
bool isBenzeneTool();
bool showDrawingToolOptions(int id,Vec at);
bool measureDrawingToolOption(MEASUREITEMSTRUCT& item);
bool drawDrawingToolOption(const DRAWITEMSTRUCT& item);
bool drawingOptionCommand(int id);
void drawLayerPanel(Graphics& g,float x,int width);
bool layerPanelCommand(int id);
} // namespace yd::editor
