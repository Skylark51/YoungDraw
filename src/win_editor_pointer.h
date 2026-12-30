#pragma once

#include "win_editor.h"

namespace yd::editor {
void matchArrow(Object& o,int handle);
void repeatDuplicate();
bool duplicateKey(int key);

int bondGuideHit(Vec at,double pickRadius);
bool scrollBondAngle(Vec at,int delta);
void resetBondAngle();
std::wstring bondAngleLabel();
Vec sproutPoint(int id);
Vec endpoint(Vec p);
Vec clickBondEndpoint(int atom,Vec pointer);
int objectAt(Vec p);
int drawingItemAt(Vec p);
bool pickSlot(Vec p);
std::optional<yd::Rect> selectionFrame(const Scene& sc,const std::vector<int>& ids);
void drawAlignment(Graphics& g,Color color);
void updateDrag();
void cancel();
void mouseDown(Vec p);
void mouseUp(Vec p);
Scene energyDragPreview(const Scene& scene);

} // namespace yd::editor
