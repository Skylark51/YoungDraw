#include "win_figure_tools.h"
#include "figure_tools.h"
#include "cdxml.h"
#include "plot_data.h"
#include "win_dialogs.h"
#include "win_editor_clipboard.h"
#include "win_editor_files.h"
#include "win_editor_render.h"
#include "win_editor_state.h"
#include "win_editor_structure.h"
#include "win_theme.h"
#include "win_ui.h"
#include <commdlg.h>
#include <sstream>

namespace yd::editor {
namespace {
using Fields = std::vector<std::string>;
using Candidate = std::function<Document(const Fields &)>;
void applyFigure(Document candidate, const std::wstring &message) {
    if (toNative(candidate) == toNative(doc))
        return;
    history.checkpoint(doc);
    doc = std::move(candidate);
    status = message + L" Ctrl+Z: 실행 취소";
    changed();
}
void figureForm(const wchar_t *title, const std::vector<ui::Field> &fields, const Candidate &build,
                const std::function<std::wstring(const Document &)> &summary = {},
                const std::function<bool(const Document &)> &review = {}) {
    std::optional<Document> candidate;
    auto validate = [&](const Fields &values) -> std::wstring {
        try {
            candidate = build(values);
            return {};
        } catch (const std::exception &e) {
            candidate.reset();
            return ui::wide(e.what());
        }
    };
    auto result = ui::form(
        win, title, fields, validate, {},
        [&](HDC dc, const RECT &box, const Fields &values) {
            if (!validate(values).empty() || !candidate)
                return;
            Graphics g(dc);
            const auto drawing = makeScene(*candidate, measure);
            const auto &b = drawing.bounds;
            const auto &palette = appearance::palette();
            const int header = 40;
            const double scale = std::min((box.right - box.left - 20) / std::max(1., b.w),
                                          (box.bottom - box.top - header - 12) / std::max(1., b.h));
            ui::drawLabel(
                g, summary ? summary(*candidate) : L"적용 전 미리보기",
                RectF(float(box.left + 8), float(box.top), float(box.right - box.left - 16), float(header)),
                12, palette.text, false);
            auto saved = g.Save();
            g.SetClip(RectF(float(box.left), float(box.top + header), float(box.right - box.left),
                            float(box.bottom - box.top - header)));
            g.TranslateTransform(float(box.left + (box.right - box.left - b.w * scale) / 2 - b.x * scale),
                                 float(box.top + header + 4 - b.y * scale));
            g.ScaleTransform(float(scale), float(scale));
            render(g, drawing, false, true);
            if (std::wstring(title).find(L"겹침") != std::wstring::npos) {
                Pen mark(Color(230, 210, 55, 35), float(1.5 / std::max(.01, scale)));
                size_t count = 0;
                for (const auto &issue : figureOverlaps(*candidate)) {
                    if (++count > 100)
                        break;
                    const auto &r = issue.overlap;
                    g.DrawRectangle(&mark, float(r.x), float(r.y), float(r.w), float(r.h));
                }
            }
            g.Restore(saved);
        },
        240);
    if (!result)
        return;
    auto final = build(*result);
    if (review && !review(final))
        return;
    applyFigure(std::move(final), std::wstring(title) + L" 적용.");
}
int selectedPlot() {
    if (auto *p = plot(primary()))
        return p->id;
    if (doc.plots.size() == 1)
        return doc.plots.front().id;
    throw std::runtime_error("설정할 에너지 그래프를 선택하세요.");
}
EnergyPlot &graph(Document &d, int id) {
    return *std::find_if(d.plots.begin(), d.plots.end(), [&](const auto &p) { return p.id == id; });
}
std::optional<std::wstring> energyFile() {
    wchar_t path[32768]{};
    OPENFILENAMEW choice{sizeof(choice)};
    choice.hwndOwner = win;
    choice.lpstrFile = path;
    choice.nMaxFile = 32768;
    choice.lpstrFilter = L"Energy table (*.csv;*.tsv)\0*.csv;*.tsv\0All files\0*.*\0";
    choice.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    choice.lpstrTitle = L"State와 경로별 에너지가 있는 표 선택";
    if (GetOpenFileNameW(&choice))
        return std::wstring(path);
    return {};
}
std::vector<int> panelIds(const Document &d) {
    std::vector<int> ids;
    for (const auto &g : d.groups)
        if (g.figurePanel)
            ids.push_back(g.id);
    return ids;
}
} // namespace
void editPublicationStyle() {
    const auto before = doc;
    const auto selected = selection;
    figureForm(
        L"논문 Figure 공통 서식",
        {{L"적용 범위", selected.empty() ? "0" : "1", false, {L"문서 전체", L"선택 영역"}},
         {L"글꼴", "Arial", false, ui::fontFamilies(win), false, 4, false, true},
         ui::numericField(L"글자 크기 (pt)", 10, 4, 72, .5),
         ui::numericField(L"결합선과 그래프 선 (pt)", .8, .1, 10, .1),
         ui::numericField(L"화살표 선 (pt)", 1, .1, 10, .1)},
        [=](const Fields &v) {
            if (v[0] == "1" && selected.empty())
                throw std::runtime_error("적용할 영역을 선택하세요.");
            return styledFigure(before,
                                {v[1], numeric(v[2], 4, 72), numeric(v[3], .1, 10), numeric(v[4], .1, 10)},
                                v[0] == "1" ? selected : std::vector<int>{});
        },
        [](const Document &) { return L"좌표와 화학종 보존. 전체 적용 시 문서 기본 글꼴도 변경됩니다."; });
}
void editEnergyComparison() {
    const int id = selectedPlot();
    if (doc.isLocked(id))
        throw std::runtime_error("그래프 잠금을 해제하세요.");
    const auto before = doc;
    figureForm(
        L"경로와 스핀 비교 서식",
        {{L"비교 표시", "0", false, {L"색상과 표식을 함께 구분", L"현재 서식 유지"}}},
        [=](const Fields &v) {
            auto next = before;
            if (v[0] == "0")
                graph(next, id) = comparisonStyle(graph(next, id));
            return next;
        },
        [](const Document &) { return L"에너지 수치 보존. 경로 이름은 기존 데이터 표에서 편집합니다."; });
}
void linkEnergySource(bool refresh) {
    const int id = selectedPlot();
    if (doc.isLocked(id))
        throw std::runtime_error("그래프 잠금을 해제하세요.");
    const auto before = doc;
    const auto original = graph(doc, id);
    if (refresh && (!original.source || original.source->path.empty()))
        throw std::runtime_error("원본 표 연결에서 CSV 또는 TSV 파일을 지정하세요.");
    std::wstring path;
    if (refresh)
        path = ui::wide(original.source->path);
    else {
        auto choice = energyFile();
        if (!choice)
            return;
        path = *choice;
    }
    auto bytes = readFile(path);
    const auto cells = readEnergySourceTable(bytes);
    EnergySource source = original.source.value_or(EnergySource{});
    source.path = ui::utf8(path);
    source.table = bytes;
    std::vector<std::wstring> states, paths;
    for (size_t r = 1; r < cells.size(); ++r)
        states.push_back(ui::wide(cells[r][0]));
    for (size_t c = 1; c < cells[0].size(); ++c)
        paths.push_back(ui::wide(cells[0][c]));
    auto index = [](const auto &names, const auto &name) {
        auto found = std::find(names.begin(), names.end(), ui::wide(name));
        return std::to_string(found == names.end() ? 0 : found - names.begin());
    };
    const std::vector<std::string> units = {"Hartree", "kcal/mol", "kJ/mol"};
    auto unit = std::find(units.begin(), units.end(), source.unit);
    if (refresh &&
        (std::find(states.begin(), states.end(), ui::wide(source.referenceState)) == states.end() ||
         std::find(paths.begin(), paths.end(), ui::wide(source.referencePath)) == paths.end()))
        throw std::runtime_error(
            "기준 상태 또는 기준 경로가 원본에서 없어졌습니다. 원본 표 연결에서 기준을 다시 지정하세요.");
    figureForm(
        refresh ? L"원본 에너지 갱신 미리보기" : L"원본 에너지 표 연결",
        {{L"원본 단위",
          std::to_string(unit == units.end() ? 0 : unit - units.begin()),
          false,
          {L"Hartree", L"kcal/mol", L"kJ/mol"}},
         {L"에너지 종류",
          source.quantity == "ΔG" ? "1" : "0",
          false,
          {L"ΔE (전자 에너지)", L"ΔG (자유 에너지)"}},
         {L"공통 기준 상태", index(states, source.referenceState), false, states},
         {L"공통 기준 경로", index(paths, source.referencePath), false, paths}},
        [=](const Fields &v) {
            auto configured = source;
            configured.unit = units.at(size_t(std::stoi(v[0])));
            configured.quantity = v[1] == "1" ? "ΔG" : "ΔE";
            configured.referenceState = ui::utf8(states.at(size_t(std::stoi(v[2]))));
            configured.referencePath = ui::utf8(paths.at(size_t(std::stoi(v[3]))));
            auto next = before;
            graph(next, id) = linkedEnergyData(original, configured);
            return next;
        },
        [=](const Document &d) {
            auto next = d;
            const auto changes = energyChanges(original, graph(next, id));
            return L"출력 단위: kcal mol⁻¹. 변경 " + std::to_wstring(changes.size()) +
                   L"개. 다음 창에서 전체 변경 수치를 확인합니다.";
        },
        [=](const Document &d) {
            auto next = d;
            const auto changes = energyChanges(original, graph(next, id));
            ui::Table rows;
            for (const auto &change : changes)
                rows.push_back({change});
            if (rows.empty())
                rows.push_back({"수치 변경 없음. 연결 설정을 저장합니다."});
            return bool(ui::table(
                win, L"전체 에너지 변경 검토", {L"상태 / 경로: 이전 값, 새 값 (kcal mol⁻¹)"}, rows,
                [&](const ui::Table &edited) {
                    return edited == rows ? std::wstring()
                                          : L"검토용 표입니다. 원본 수치는 원본 파일에서 수정하세요.";
                },
                false,
                L"적용하면 위 변경값과 원본 연결 설정을 함께 저장합니다. 취소하면 문서가 유지됩니다."));
        });
}
void editChemicalTypography() {
    const auto before = doc;
    const auto selected = selection;
    figureForm(
        L"화학 첨자 표기 점검",
        {{L"범위", selected.empty() ? "0" : "1", false, {L"문서 전체", L"선택 영역"}}},
        [=](const Fields &v) {
            if (v[0] == "1" && selected.empty())
                throw std::runtime_error("표기를 정리할 영역을 선택하세요.");
            auto next = before;
            normalizeChemicalLabels(next, v[0] == "1" ? selected : next.editableIds());
            return next;
        },
        [](const Document &) {
            return L"산화수와 첨자 서식 정리. 전하, 라디칼 수, 동위원소 값과 좌표 보존.";
        });
}
void inspectMechanismLayout() {
    const auto before = doc;
    int id = primary();
    if (!reaction(id) && doc.reactions.size() == 1)
        id = doc.reactions.front().id;
    figureForm(
        L"메커니즘 겹침 점검과 간격",
        {{L"작업",
          "0",
          false,
          {L"현재 배치 점검", L"선택 메커니즘 간격 정리", L"선택 메커니즘 프레임 위치 고정",
           L"프레임 위치 고정 해제"}},
         ui::numericField(L"추가 여백 (pt)", 12, 0, 200, 2)},
        [=](const Fields &v) {
            if (v[0] == "0")
                return before;
            if (v[0] == "1")
                return spacedMechanism(before, id, numeric(v[1], 0, 200), false);
            auto next = before;
            auto r = std::find_if(next.reactions.begin(), next.reactions.end(),
                                  [&](const auto &r) { return r.id == id; });
            if (r == next.reactions.end())
                throw std::runtime_error("메커니즘을 선택하세요.");
            r->fixedFrames = v[0] == "2";
            return next;
        },
        [](const Document &d) {
            const auto issues = figureOverlaps(d);
            std::wstring text = L"겹침 후보 " + std::to_wstring(issues.size()) + L"쌍";
            if (!issues.empty())
                text +=
                    L". 객체 " + std::to_wstring(issues[0].first) + L", " + std::to_wstring(issues[0].second);
            return text;
        });
}
void registerFigurePanel() {
    applyFigure(addFigurePanel(doc, selection), L"선택 영역을 Figure 패널로 등록했습니다.");
}
void editFigurePanels() {
    const auto before = doc;
    const auto panels = panelIds(before);
    if (panels.empty())
        throw std::runtime_error("패널에 넣을 객체를 선택한 뒤 패널 등록을 사용하세요.");
    std::string order;
    for (size_t i = 0; i < panels.size(); ++i)
        order += (i ? " " : "") + std::to_string(i + 1);
    figureForm(L"다중 패널 정렬",
               {{L"패널 순서 (예: 2 1 3)", order},
                ui::numericField(L"열 수", std::min(2., double(panels.size())), 1, double(panels.size()), 1),
                ui::numericField(L"패널 간격 (pt)", 20, 0, 300, 2),
                ui::numericField(L"패널 문자 크기 (pt)", 10, 4, 72, .5),
                {L"크기", "0", false, {L"기존 크기 유지", L"구조와 이미지 너비 통일"}}},
               [=](const Fields &v) {
                   std::istringstream in(v[0]);
                   std::vector<int> chosen;
                   int index;
                   while (in >> index) {
                       if (index < 1 || index > int(panels.size()))
                           throw std::runtime_error("패널 번호를 확인하세요.");
                       chosen.push_back(panels[size_t(index - 1)]);
                   }
                   if (!in.eof() || chosen.size() != panels.size())
                       throw std::runtime_error("전체 패널 번호를 한 번씩 입력하세요.");
                   return arrangedFigurePanels(before, chosen, int(numeric(v[1], 1, double(panels.size()))),
                                               numeric(v[2], 0, 300), numeric(v[3], 4, 72), v[4] == "1");
               });
}
void editTocFigure() {
    const auto before = doc;
    figureForm(
        L"TOC와 Graphical Abstract 출력 규격",
        {{L"출력 규격", "0", false, {L"지정 크기 적용", L"일반 캔버스로 복귀"}},
         ui::numericField(L"가로 (pt)", doc.figureWidthPt > 0 ? doc.figureWidthPt : 240, 36, 2000, 1),
         ui::numericField(L"세로 (pt)", doc.figureHeightPt > 0 ? doc.figureHeightPt : 120, 36, 2000, 1)},
        [=](const Fields &v) {
            auto next = before;
            if (v[0] == "1") {
                next.figureWidthPt = next.figureHeightPt = 0;
                return next;
            }
            return tocFigure(before, numeric(v[1], 36, 2000), numeric(v[2], 36, 2000));
        },
        [](const Document &d) {
            if (d.figureWidthPt <= 0)
                return std::wstring(L"일반 캔버스");
            const auto report = publicationCheck(makeScene(d, measure), d.figureWidthPt);
            return L"SVG 출력: " + ui::wide(number(d.figureWidthPt)) + L" × " +
                   ui::wide(number(d.figureHeightPt)) + L" pt. 글자와 선 검사 경고 " +
                   std::to_wstring(report.warnings.size()) + L"개";
        });
}
} // namespace yd::editor
