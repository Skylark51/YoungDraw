#include "figure_tools.h"
#include "plot_data.h"
#include "mechanism_data.h"
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace yd {
namespace {
bool has(const std::vector<int> &ids, int id) { return std::find(ids.begin(), ids.end(), id) != ids.end(); }
std::string precise(double value) {
    std::ostringstream s;
    s.imbue(std::locale::classic());
    s << std::setprecision(17) << value;
    return s.str();
}
double unitFactor(const std::string &unit) {
    if (unit == "Hartree")
        return 627.5094740631;
    if (unit == "kcal/mol" || unit == "kcal mol^{-1}")
        return 1;
    if (unit == "kJ/mol" || unit == "kJ mol^{-1}")
        return 1 / 4.184;
    throw std::runtime_error("지원 단위: Hartree, kcal/mol, kJ/mol");
}
double cellNumber(const std::string &text) {
    size_t end = 0;
    double value = std::stod(text, &end);
    if (end != text.size() || !std::isfinite(value) || std::abs(value) > 1e8)
        throw std::runtime_error("에너지는 유한한 숫자로 입력하세요.");
    return value;
}
std::vector<int> contentIds(const Document &d, const Group &group) {
    auto ids = d.subset({group.id}).allIds();
    for (const auto &o : d.objects)
        if (o.panelLabel)
            ids.erase(std::remove(ids.begin(), ids.end(), o.id), ids.end());
    return ids;
}
Document panelDrawing(const Document &d, const std::vector<int> &ids) {
    auto isolated = d;
    isolated.figureWidthPt = isolated.figureHeightPt = 0;
    isolated.groups.erase(std::remove_if(isolated.groups.begin(), isolated.groups.end(),
                                         [](const auto &g) { return g.figurePanel; }),
                          isolated.groups.end());
    auto content = isolated.subset(ids);
    content.objects.erase(std::remove_if(content.objects.begin(), content.objects.end(),
                                         [](const auto &o) { return o.panelLabel; }),
                          content.objects.end());
    return content;
}
std::string panelName(size_t index) {
    std::string name;
    do {
        name.insert(name.begin(), char('a' + index % 26));
        if (index < 26)
            break;
        index = index / 26 - 1;
    } while (true);
    return "(" + name + ")";
}
void requireUnlocked(const Document &d, const std::vector<int> &ids) {
    for (int id : ids)
        if (d.isLocked(id))
            throw std::runtime_error("선택 영역에 잠긴 객체가 있습니다. 잠금을 해제한 뒤 적용하세요.");
}
} // namespace
Document styledFigure(const Document &source, const FigureStyle &style, const std::vector<int> &selection) {
    if (style.font.empty() || !std::isfinite(style.fontSize) || style.fontSize < 4 || style.fontSize > 72 ||
        !std::isfinite(style.lineWidth) || style.lineWidth < .1 || style.lineWidth > 10 ||
        !std::isfinite(style.arrowWidth) || style.arrowWidth < .1 || style.arrowWidth > 10)
        throw std::runtime_error("글자 크기와 선 굵기를 확인하세요.");
    Document result = source;
    const auto ids = selection.empty() ? source.editableIds() : source.subset(selection).allIds();
    auto selected = [&](int id) { return has(ids, id) && !source.isLocked(id); };
    for (auto &atom : result.atoms)
        if (selected(atom.id)) {
            const double old = atom.labelSize.value_or(source.style.fontSize);
            atom.labelSize = style.fontSize / std::max(.01, atom.drawingScale);
            atom.labelFont = style.font;
            for (auto &run : atom.labelRuns) {
                run.font = style.font;
                run.size *= style.fontSize / (old * std::max(.01, atom.drawingScale));
            }
        }
    for (auto &bond : result.bonds)
        if (selected(bond.id) || (selected(bond.a) && selected(bond.b))) {
            bond.lineWidth = style.lineWidth / std::max(.01, bond.drawingScale);
            bond.boldWidth = style.lineWidth * 2.5 / std::max(.01, bond.drawingScale);
        }
    for (auto &object : result.objects)
        if (selected(object.id)) {
            if (object.kind == ObjectKind::Text) {
                const double old = object.fontSize;
                object.font = style.font;
                object.fontSize = style.fontSize;
                for (auto &run : object.runs) {
                    run.font = style.font;
                    run.size *= style.fontSize / old;
                }
            } else if (object.kind != ObjectKind::Image)
                object.width = object.head ? style.arrowWidth : style.lineWidth;
        }
    for (auto &plot : result.plots)
        if (selected(plot.id)) {
            plot.fontFamily = style.font;
            plot.inkScale = 1;
            plot.thinLines = false;
            plot.legendFontFamily = style.font;
            plot.axisFontSize = plot.tickFontSize = plot.valueFontSize = plot.energyLabelFontSize =
                plot.stateFontSize = plot.legendFontSize = style.fontSize;
            plot.fixedValueFontSize = true;
            plot.xAxisWidth = plot.yAxisWidth = plot.curveWidth = style.lineWidth;
            for (auto &path : plot.series)
                path.width = style.lineWidth;
            for (auto &state : plot.states) {
                state.gapStyle.fontFamily = style.font;
                state.gapStyle.fontSize = style.fontSize;
            }
            for (auto &stage : plot.stages) {
                stage.fontSize = style.fontSize;
                stage.arrowWidth = style.arrowWidth;
            }
        }
    for (auto &reaction : result.reactions)
        if (selected(reaction.id)) {
            reaction.captionFontSize = style.fontSize;
            reaction.fontFamily = style.font;
            reaction.arrowWidth = style.arrowWidth;
        }
    if (selection.empty())
        result.style.labelFont = style.font;
    normalizeChemicalLabels(result, ids);
    return result;
}
EnergyPlot comparisonStyle(const EnergyPlot &source) {
    EnergyPlot result = source;
    if (result.series.empty()) {
        EnergySeries path;
        for (auto &s : result.states)
            path.values.push_back(s.energy);
        result.series.push_back(path);
    }
    static const char *colors[] = {"#0072B2", "#D55E00", "#009E73", "#CC79A7", "#E69F00", "#56B4E9"};
    for (size_t i = 0; i < result.series.size(); ++i) {
        auto &path = result.series[i];
        path.color = colors[i % 6];
        path.dash = int(i / 6) % 3;
        path.marker = 1 + int(i % 4);
        path.width = 1.6;
    }
    result.legendVisibility = 1;
    return result;
}
EnergyCells readEnergySourceTable(const std::string &bytes) {
    if (bytes.empty() || bytes.size() > 4 * 1024 * 1024)
        throw std::runtime_error("에너지 표는 4 MB 이하로 지정하세요.");
    std::string input = bytes;
    if (input.compare(0, 3, "\xEF\xBB\xBF") == 0)
        input.erase(0, 3);
    const auto newline = input.find('\n');
    const auto header = input.substr(0, newline);
    const char separator = header.find('\t') != std::string::npos ? '\t' : ',';
    EnergyCells rows;
    std::vector<std::string> row;
    std::string cell;
    bool quoted = false, closed = false;
    auto field = [&]() {
        const auto first = cell.find_first_not_of(" \r\t"), last = cell.find_last_not_of(" \r\t");
        row.push_back(first == std::string::npos ? "" : cell.substr(first, last - first + 1));
        cell.clear();
        closed = false;
    };
    auto line = [&]() {
        field();
        if (std::any_of(row.begin(), row.end(), [](const auto &v) { return !v.empty(); }))
            rows.push_back(row);
        row.clear();
        if (rows.size() > 101)
            throw std::runtime_error("에너지 표는 100개 상태까지 지원합니다.");
    };
    for (size_t i = 0; i < input.size(); ++i) {
        const char c = input[i];
        if (quoted) {
            if (c == '"') {
                if (i + 1 < input.size() && input[i + 1] == '"') {
                    cell += '"';
                    ++i;
                } else {
                    quoted = false;
                    closed = true;
                }
            } else
                cell += c;
            continue;
        }
        if (c == '"') {
            if (!cell.empty() || closed)
                throw std::runtime_error("CSV 따옴표 위치를 확인하세요.");
            quoted = true;
        } else if (c == separator)
            field();
        else if (c == '\n')
            line();
        else if (c != '\r') {
            if (closed && c != ' ' && c != '\t')
                throw std::runtime_error("CSV 따옴표 뒤 구분자를 확인하세요.");
            cell += c;
        }
    }
    if (quoted)
        throw std::runtime_error("CSV 따옴표가 닫히지 않았습니다.");
    if (!cell.empty() || !row.empty())
        line();
    if (rows.size() < 3 || rows[0].size() < 2 || rows[0].size() > 17)
        throw std::runtime_error("첫 행은 State,경로명이며 상태는 2~100개, 경로는 1~16개입니다.");
    std::set<std::string> names;
    for (size_t c = 1; c < rows[0].size(); ++c)
        if (rows[0][c].empty() || !names.insert(rows[0][c]).second)
            throw std::runtime_error("경로명은 비어 있지 않은 고유한 이름이어야 합니다.");
    names.clear();
    for (size_t r = 1; r < rows.size(); ++r) {
        if (rows[r].size() != rows[0].size() || rows[r][0].empty() || !names.insert(rows[r][0]).second)
            throw std::runtime_error("행의 열 수와 고유한 상태 이름을 확인하세요.");
        for (size_t c = 1; c < rows[r].size(); ++c)
            if (!rows[r][c].empty())
                cellNumber(rows[r][c]);
    }
    return rows;
}
EnergyPlot linkedEnergyData(const EnergyPlot &original, const EnergySource &source) {
    if (source.quantity != "ΔE" && source.quantity != "ΔG")
        throw std::runtime_error("에너지 종류는 ΔE 또는 ΔG로 지정하세요.");
    const auto cells = readEnergySourceTable(source.table);
    const double factor = unitFactor(source.unit);
    size_t refRow = 0, refColumn = 0;
    for (size_t r = 1; r < cells.size(); ++r)
        if (cells[r][0] == source.referenceState)
            refRow = r;
    for (size_t c = 1; c < cells[0].size(); ++c)
        if (cells[0][c] == source.referencePath)
            refColumn = c;
    if (!refRow || !refColumn || cells[refRow][refColumn].empty())
        throw std::runtime_error("기준 상태와 기준 경로에 원본 에너지가 필요합니다.");
    const double baseline = cellNumber(cells[refRow][refColumn]);
    EnergyPlot base = original;
    std::vector<EnergySeries> paths;
    for (size_t c = 1; c < cells[0].size(); ++c) {
        auto found = std::find_if(base.series.begin(), base.series.end(),
                                  [&](const auto &path) { return path.name == cells[0][c]; });
        if (found != base.series.end())
            paths.push_back(*found);
        else {
            EnergySeries path;
            path.name = cells[0][c];
            path.values.resize(base.states.size());
            path.present.assign(base.states.size(), false);
            paths.push_back(path);
        }
    }
    // Source links describe independent numeric cells; old shared-point indices
    // must not make a refreshed cell silently overwrite another pathway.
    for (auto &path : paths) {
        path.sharedStart = false;
        path.branchSource = path.branchState = -1;
    }
    auto remapPath = [&](int index) {
        if (index < 0 || base.series.empty())
            return index;
        if (size_t(index) >= base.series.size())
            throw std::runtime_error("기존 그래프의 경로 참조를 확인하세요.");
        const auto found = std::find_if(paths.begin(), paths.end(), [&](const auto &path) {
            return path.name == base.series[size_t(index)].name;
        });
        if (found == paths.end())
            throw std::runtime_error("주석이 참조하는 기존 경로 이름을 원본 표에서 유지하세요.");
        return int(found - paths.begin());
    };
    for (auto &state : base.states) {
        if (state.labelPlacement == 1 || state.labelPlacement == 2 || state.labelPlacement == 4)
            state.labelPath = remapPath(state.labelPath);
        if (state.gapFrom >= 0)
            state.gapPath = remapPath(state.gapPath);
        if (state.breakAfter)
            state.breakPath = remapPath(state.breakPath);
        if (state.photoPath >= 0)
            state.photoPath = remapPath(state.photoPath);
    }
    if (!base.crossings.empty() &&
        (paths.size() != base.series.size() ||
         !std::equal(paths.begin(), paths.end(), base.series.begin(),
                     [](const auto &a, const auto &b) { return a.name == b.name; })))
        throw std::runtime_error("교차점이 있는 그래프의 경로 이름과 순서를 유지하세요.");
    base.series = std::move(paths);
    EnergyCells converted(cells.begin() + 1, cells.end());
    for (auto &row : converted)
        for (size_t c = 1; c < row.size(); ++c)
            if (!row[c].empty())
                row[c] = precise((cellNumber(row[c]) - baseline) * factor);
    auto result = energyGridData(base, converted);
    result.unit = "kcal mol^{-1}";
    result.energySymbol = source.quantity;
    result.yLabel = source.quantity;
    result.source = source;
    result.yMin.reset();
    result.yMax.reset();
    return result;
}
std::vector<std::string> energyChanges(const EnergyPlot &before, const EnergyPlot &after) {
    std::vector<std::string> result;
    for (size_t r = 0; r < after.states.size(); ++r) {
        const auto oldState = std::find_if(before.states.begin(), before.states.end(),
                                           [&](const auto &s) { return s.label == after.states[r].label; });
        for (const auto &path : after.series) {
            const auto oldPath = std::find_if(before.series.begin(), before.series.end(),
                                              [&](const auto &p) { return p.name == path.name; });
            const size_t old = size_t(oldState - before.states.begin());
            const bool had = oldState != before.states.end() && oldPath != before.series.end() &&
                             oldPath->hasValue(old),
                       hasNow = path.hasValue(r);
            if (had == hasNow && (!had || oldPath->values[old] == path.values[r]))
                continue;
            result.push_back(after.states[r].label + " / " + path.name + ": " +
                             (had ? precise(oldPath->values[old]) : "빈칸") + " -> " +
                             (hasNow ? precise(path.values[r]) : "빈칸"));
        }
    }
    for (const auto &s : before.states)
        if (std::none_of(after.states.begin(), after.states.end(),
                         [&](const auto &t) { return s.label == t.label; }))
            result.push_back(s.label + ": 상태 삭제");
    for (const auto &p : before.series)
        if (std::none_of(after.series.begin(), after.series.end(),
                         [&](const auto &t) { return p.name == t.name; }))
            result.push_back(p.name + ": 경로 삭제");
    return result;
}
std::vector<LayoutIssue> figureOverlaps(const Document &d, const std::vector<int> &selection) {
    const auto scene = makeScene(d);
    std::vector<LayoutIssue> result;
    auto chosen = [&](int id) { return selection.empty() || has(selection, id); };
    for (auto a = scene.objectBounds.begin(); a != scene.objectBounds.end(); ++a)
        for (auto b = std::next(a); b != scene.objectBounds.end(); ++b) {
            if (!chosen(a->first) && !chosen(b->first))
                continue;
            if (d.bond(a->first) || d.bond(b->first))
                continue;
            if (d.atom(a->first) && d.atom(b->first) &&
                std::any_of(d.bonds.begin(), d.bonds.end(), [&](const auto &edge) {
                    return (edge.a == a->first && edge.b == b->first) ||
                           (edge.b == a->first && edge.a == b->first);
                }))
                continue;
            bool attached = false;
            for (const auto &p : d.plots)
                for (const auto &s : p.states)
                    if ((p.id == a->first && (has(s.above, b->first) || has(s.below, b->first))) ||
                        (p.id == b->first && (has(s.above, a->first) || has(s.below, a->first))))
                        attached = true;
            for (const auto &r : d.reactions) {
                for (const auto &s : r.slots)
                    if ((r.id == a->first && has(s.members, b->first)) ||
                        (r.id == b->first && has(s.members, a->first)))
                        attached = true;
                for (const auto &l : r.links)
                    if ((r.id == a->first && has(l.members, b->first)) ||
                        (r.id == b->first && has(l.members, a->first)))
                        attached = true;
            }
            if (attached)
                continue;
            const auto &x = a->second;
            const auto &y = b->second;
            const double l = std::max(x.x, y.x), t = std::max(x.y, y.y), r = std::min(x.x + x.w, y.x + y.w),
                         bottom = std::min(x.y + x.h, y.y + y.h);
            if (r - l > 1 && bottom - t > 1)
                result.push_back({a->first, b->first, {l, t, r - l, bottom - t}});
        }
    return result;
}
Document spacedMechanism(const Document &source, int id, double clearance, bool preserve) {
    if (!std::isfinite(clearance) || clearance < 0 || clearance > 200)
        throw std::runtime_error("여백은 0~200 pt로 지정하세요.");
    auto result = source;
    auto found = std::find_if(result.reactions.begin(), result.reactions.end(),
                              [&](const auto &r) { return r.id == id; });
    if (found == result.reactions.end())
        throw std::runtime_error("정리할 메커니즘을 선택하세요.");
    if (preserve)
        return result;
    if (found->fixedFrames)
        throw std::runtime_error(
            "메커니즘 프레임 위치가 고정되어 있습니다. 위치 고정을 해제한 뒤 간격을 정리하세요.");
    auto members = source.subset({id}).allIds();
    requireUnlocked(source, members);
    optimizeMechanism(result, {id}, false);
    found = std::find_if(result.reactions.begin(), result.reactions.end(),
                         [&](const auto &r) { return r.id == id; });
    auto before = *found;
    found->spacing += clearance;
    found->rowGap += clearance;
    if (found->explicitConnections())
        found->fixedFrames = true;
    for (size_t i = 0; i < found->slots.size(); ++i)
        result.translate(found->slots[i].members, reactionSlot(*found, i) - reactionSlot(before, i), false);
    for (size_t i = 0; i < found->links.size(); ++i) {
        const auto &ids = found->links[i].members;
        if (ids.empty())
            continue;
        const auto b = makeScene(result.subset(ids)).bounds;
        result.translate(ids,
                         mechanismStructureCenter(*found, i, result.style, b.w, b.h) -
                             Vec{b.x + b.w / 2, b.y + b.h / 2},
                         false);
    }
    return result;
}
Document addFigurePanel(const Document &source, const std::vector<int> &members) {
    if (members.empty())
        throw std::runtime_error("패널에 포함할 객체를 먼저 선택하세요.");
    auto result = source;
    auto part = source.subset(members);
    auto ids = part.allIds();
    requireUnlocked(source, ids);
    if (ids.empty())
        throw std::runtime_error("패널에 포함할 편집 가능한 객체를 선택하세요.");
    for (const auto &g : source.groups)
        if (g.figurePanel) {
            auto used = source.subset({g.id}).allIds();
            for (int id : ids)
                if (has(used, id))
                    throw std::runtime_error(
                        "이미 패널에 속한 객체입니다. 기존 패널은 패널 정렬에서 편집하세요.");
        }
    Object label;
    label.id = result.nextId++;
    label.kind = ObjectKind::Text;
    label.panelLabel = true;
    label.centerText = false;
    label.fontSize = 10;
    label.text = panelName(std::count_if(source.groups.begin(), source.groups.end(),
                                         [](const auto &g) { return g.figurePanel; }));
    label.points = {{makeScene(part).bounds.x, makeScene(part).bounds.y - 18}};
    ids.push_back(label.id);
    for (const auto &group : part.groups)
        ids.push_back(group.id);
    result.objects.push_back(label);
    result.groups.push_back({result.nextId++, ids, true});
    return result;
}
Document arrangedFigurePanels(const Document &source, const std::vector<int> &order, int columns, double gap,
                              double labelSize, bool equalWidth) {
    if (order.empty() || order.size() > 52 || columns < 1 || columns > int(order.size()) ||
        !std::isfinite(gap) || gap < 0 || gap > 300 || !std::isfinite(labelSize) || labelSize < 4 ||
        labelSize > 72)
        throw std::runtime_error("패널 수와 간격, 글자 크기를 확인하세요.");
    std::set<int> unique;
    Document result = source;
    std::vector<std::vector<int>> ids;
    std::vector<Rect> boxes;
    double width = 0, height = 0;
    for (int id : order) {
        const auto group = std::find_if(source.groups.begin(), source.groups.end(),
                                        [&](const auto &g) { return g.id == id && g.figurePanel; });
        if (group == source.groups.end() || !unique.insert(id).second)
            throw std::runtime_error("패널 ID를 중복 없이 지정하세요.");
        auto members = contentIds(source, *group);
        requireUnlocked(source, members);
        if (members.empty())
            throw std::runtime_error("빈 패널을 제거하거나 내용을 넣으세요.");
        ids.push_back(members);
        boxes.push_back(makeScene(panelDrawing(source, members)).bounds);
        width = std::max(width, boxes.back().w);
        height = std::max(height, boxes.back().h);
    }
    if (equalWidth) {
        for (size_t i = 0; i < ids.size(); ++i) {
            if (std::any_of(result.plots.begin(), result.plots.end(),
                            [&](const auto &p) { return has(ids[i], p.id); }) ||
                std::any_of(result.reactions.begin(), result.reactions.end(),
                            [&](const auto &r) { return has(ids[i], r.id); }))
                throw std::runtime_error("동일 너비 배율은 구조와 이미지 패널에 적용됩니다. 그래프는 기존 축 "
                                         "크기 설정을 사용하세요.");
            scaleStructures(result, ids[i], width / std::max(1., boxes[i].w));
            boxes[i] = makeScene(panelDrawing(result, ids[i])).bounds;
            height = std::max(height, boxes[i].h);
        }
    }
    const Vec start{boxes.front().x, boxes.front().y};
    for (size_t i = 0; i < ids.size(); ++i) {
        Vec target = start + Vec{double(i % columns) * (width + gap),
                                 double(i / columns) * (height + gap + labelSize * 1.5)};
        result.translate(ids[i], target - Vec{boxes[i].x, boxes[i].y}, false);
        const auto group = std::find_if(result.groups.begin(), result.groups.end(),
                                        [&](const auto &g) { return g.id == order[i]; });
        for (auto &object : result.objects)
            if (object.panelLabel && has(group->members, object.id)) {
                object.text = panelName(i);
                object.fontSize = labelSize;
                object.points = {target - Vec{0, labelSize * 1.5}};
            }
    }
    return result;
}
Document figureTemplate(const Document &source) {
    auto result = source;
    for (auto &plot : result.plots)
        if (plot.source)
            plot.source->path.clear();
    return result;
}
Document tocFigure(const Document &source, double width, double height) {
    if (!std::isfinite(width) || !std::isfinite(height) || width < 36 || width > 2000 || height < 36 ||
        height > 2000)
        throw std::runtime_error("출력 크기는 각각 36~2000 pt로 지정하세요.");
    auto result = source;
    result.figureWidthPt = width;
    result.figureHeightPt = height;
    return result;
}
} // namespace yd
