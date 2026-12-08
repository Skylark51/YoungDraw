#pragma once
#include "scene.h"

namespace yd {
struct FigureStyle {
    std::string font = "Arial";
    double fontSize = 10, lineWidth = .8, arrowWidth = 1.;
};
// All operations return candidates. A rejected preview never mutates its source.
Document styledFigure(const Document &, const FigureStyle &, const std::vector<int> &selection = {});
EnergyPlot comparisonStyle(const EnergyPlot &);
using EnergyCells = std::vector<std::vector<std::string>>;
EnergyCells readEnergySourceTable(const std::string &);
EnergyPlot linkedEnergyData(const EnergyPlot &, const EnergySource &);
std::vector<std::string> energyChanges(const EnergyPlot &, const EnergyPlot &);
struct LayoutIssue {
    int first = 0, second = 0;
    Rect overlap;
};
std::vector<LayoutIssue> figureOverlaps(const Document &, const std::vector<int> &selection = {});
Document spacedMechanism(const Document &, int reactionId, double clearance, bool preservePositions);
Document addFigurePanel(const Document &, const std::vector<int> &members);
Document arrangedFigurePanels(const Document &, const std::vector<int> &order, int columns, double gap,
                              double labelSize, bool equalWidth = false);
Document figureTemplate(const Document &);
Document tocFigure(const Document &, double widthPt, double heightPt);
} // namespace yd
