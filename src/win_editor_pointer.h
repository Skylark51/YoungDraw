#pragma once

#include "win_editor.h"

namespace yd::editor {

Vec sproutPoint(int id);
Vec endpoint(Vec p);
Vec clickBondEndpoint(int atom,Vec pointer);
int objectAt(Vec p);
int drawingItemAt(Vec p);
bool pickSlot(Vec p);
void updateDrag();
void cancel();
void mouseDown(Vec p);
void mouseUp(Vec p);
Scene energyDragPreview(const Scene& scene);

} // namespace yd::editor
