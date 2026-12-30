#pragma once
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>
#include <optional>
#include <set>

namespace yd {
constexpr double pi = 3.14159265358979323846;
constexpr double benzeneBondScale = .75;
constexpr double benzeneConnectorScale = .85;
struct Vec {
    double x=0, y=0;
    Vec operator+(Vec b) const { return {x+b.x,y+b.y}; }
    Vec operator-(Vec b) const { return {x-b.x,y-b.y}; }
    Vec operator*(double k) const { return {x*k,y*k}; }
    double length() const { return std::hypot(x,y); }
};
struct Style {
    double bondLength=30, lineWidth=2, boldWidth=3.2, margin=2;
    double hashSpacing=2.7, bondSpacing=.12, fontSize=14;
    int labelFace=1;
    std::string labelFont="Arial";
};
enum class BondKind { Single, Double, Triple, Wedge, Hash, Dash, Bold, Wavy, Aromatic, Dative, Dot, PartialTriple };
struct TextRun { std::string text,color="#000000",font="Arial"; double size=10; int face=0; };
inline constexpr char partialChargeColor[]="#17699d";
inline constexpr char spinDensityColor[]="#a13e62";
inline constexpr char mayerOrderColor[]="#6848a1";
inline constexpr char distanceLabelColor[]="#21766a";
inline constexpr char angleLabelColor[]="#a4591b";
struct MolecularValue {
    std::optional<double> value;
    std::string color;
};
struct Atom { int id; Vec p; int element=6; int charge=0,isotope=0,explicitH=-1,radical=0; std::string label; bool protect=false; std::vector<TextRun> labelRuns; Vec labelOffset; std::string color="#000000"; Vec annotationOffset; bool annotationManual=false; double drawingScale=1;
    std::optional<double> mullikenSpin;
    // Depth in drawing points at drawingScale=1. XY remains directly editable.
    std::optional<double> depth;
    std::optional<double> labelSize, labelMargin;
    std::optional<double> labelAlignment; // Horizontal bond reference within the label: 0 left, 1 right.
    Vec labelAdjustment; // Additional label translation in drawing points; skeleton stays fixed.
    std::optional<int> labelFace;
    std::string labelFont; // Empty follows the document; selection formatting keeps implicit H/C semantics.
    MolecularValue partialCharge;
    std::string mullikenSpinColor;
    void preserveStyle(const Style& from,const Style& to);
};
struct Bond { int id, a, b; BondKind kind=BondKind::Single; int doubleSide=0; std::string customOrder,customDisplay; std::string color="#000000"; double drawingScale=1;
    std::optional<double> lineWidth, boldWidth, hashSpacing, doubleGap;
    std::optional<int> zOrder; // Imported 2D bond stacking; no invented 3D coordinates.
    std::string depthRearColor; // Local rear crossing accent; never the visible scaffold ink.
    std::string depthColor; // Original ink before automatic depth shading.
    MolecularValue mayerOrder;
    void preserveStyle(const Style& from,const Style& to);
};
enum class ObjectKind { Line, Curve, Text, Ellipse, Rectangle, Image };
struct ArrowCross { int index=-1; bool enabled=false; double width=4,size=14; std::string color="#ff0000"; };
struct MechanismLink {
    int from=0,to=1; // from -1: common external vertical spine.
    std::vector<int> members;
    double bend=0; // Signed quadratic control offset as a fraction of the chord length.
    std::string name; // Optional branch name displayed with its connection.
    bool structureSpace=false; // Optional empty TS drawing area; editor-only when unfilled.
};
struct Object {
    int id=0; ObjectKind kind=ObjectKind::Line; std::vector<Vec> points;
    std::string text,color="#000000",imageHex,mime="image/png",font="Arial";
    double width=2,fontSize=14; int dash=0,head=0,face=1; bool closed=false,filled=false;
    std::vector<TextRun> runs;
    int sourceAtom=0,targetAtom=0; bool autoRoute=false;
    int sourceBond=0,targetBond=0; double sourceBondT=.5,targetBondT=.5;
    bool centerText=true;
    int textAlignment=-1; // -1 preserves legacy centerText; 0 left, 1 center, 2 right, 3 justify.
    ArrowCross cross;
    bool panelLabel=false; // Editable label belonging to a Figure panel group.
};
struct Slot { std::string label; std::vector<int> members; std::string energy; bool startsRow=false; };
struct CaptionColor { int role=0,index=-1; std::string color; };
struct Reaction {
    int id=0; Vec p; double spacing=120,slotWidth=64,slotHeight=65;
    std::vector<Slot> slots; std::vector<std::string> above,below; int arrowType=0; bool cyclic=false; std::string unit="kcal mol^{-1}";
    std::vector<int> arrowTypes; // Per-connection override: -1 inherits arrowType, 0 forward, 1 equilibrium.
    std::vector<int> cycleStages; // Ordered circular backbone in an explicit graph with external branches.
    std::string centerLabel;
    double captionFontSize=0,cycleRadius=0; // 0 uses automatic sizing.
    std::vector<int> hiddenArrows; // Connector indices omitted from the ring.
    std::string textColor; // Empty preserves the default caption and spin colors.
    std::vector<CaptionColor> captionColors;
    int wrapColumns=0; // 0: one row; positive: alternating left/right rows (ignored for cycles).
    bool vertical=false; // Straight mechanism runs from top to bottom.
    std::vector<MechanismLink> links; // Explicit reaction graph; empty uses sequential connectors.
    std::vector<Vec> slotGrid; // Frame positions in column/row units.
    std::vector<ArrowCross> crosses;
    double rowGap=100; // Minimum clear vertical space between structure boxes.
    bool manualConnections=false; // Empty links can intentionally mean no arrows.
    double arrowLength=0; // 0: caption-driven automatic length.
    bool fixedFrames=false; // Keep the explicit column and row of each stage during sizing.
    bool circularMerge=false; // Fit both directed branches to a shared circle.
    std::string energySymbol; // Empty retains the original unit-only header.
    std::string fontFamily; // Empty follows the document caption font.
    double arrowWidth=0; // 0 follows automatic mechanism arrow sizing.
    bool explicitConnections() const {return manualConnections||!links.empty();}
};
struct StructureBorder {
    bool enabled=false;
    std::string color="#000000";
    double padding=8,width=1; // Clear space and stroke width in drawing points.
};
struct EnergyGapStyle {
    std::string fontFamily,color="#000000"; // Empty font follows the graph.
    double fontSize=0; // 0 follows the data value size; otherwise 4..72 pt.
    int face=-1; // -1 follows the graph; 0..3 regular, bold, italic, bold italic.
};
struct EnergyState {
    std::string label; double energy=0; std::vector<int> above,below; int marker=-1; std::optional<double> position;
    int labelPlacement=0,labelPath=0; // 0 axis, 1 above curve, 2 below curve, 3 hidden, 4 below the data value.
    Vec labelOffset;
    bool transitionState=false,breakAfter=false;
    double breakPosition=.5; // Fraction of the following connector, marked with //.
    int gapFrom=-1,gapPath=0; // -1 hides the gap; otherwise a state on the selected path.
    Vec gapOffset{-24,0};
    double breakScale=1;int breakPath=0; // Vertical display scale over the energy interval across //; data stays unchanged.
    double breakOmit=0,breakUpperScale=1; // Omitted energy amount (0 uses percentage), and scale above the break.
    int breakStyle=0; // 0 double slash, 1 wave with automatic empty-energy interval selection.
    std::optional<double> breakLow,breakHigh; // Explicit compressed energy interval; both empty selects automatically.
    std::string gapLabel; // Empty: automatically calculated signed delta G (double dagger for TS).
    int photoPath=-1; // Selected path for an hν arrow to the adjacent material level.
    StructureBorder aboveBorder,belowBorder;
    EnergyGapStyle gapStyle;
};
inline constexpr double maxStageArrowWidth=100.;
struct MechanismStage {
    std::string label;
    double start=0,end=100,fontSize=0,arrowWidth=0,arrowHeadSize=0; // Percent span; 0 font matches state captions.
    bool captionBelow=false;
    Vec offset; // Move the arrow and caption together in plot points.
    int row=0; // 0 places non-overlapping ranges on the same row automatically.
    bool levelRange=false; // Percentages span the outer material level centers.
};
// Empty color entries inherit the pathway color. Segment i joins states i and i+1.
struct EnergySeries { std::string name="Path 1",color="#000000"; std::vector<double> values; int dash=1; double width=3.5; int marker=1; double markerSize=2.5; std::vector<bool> present; std::vector<std::string> levelColors,segmentColors,valueLabels; bool sharedStart=false;
    int branchSource=-1,branchState=-1; // Explicit shared point; later energies are independent table cells.
    bool hasValue(size_t i) const {return i<values.size()&&(present.empty()||(i<present.size()&&present[i]));} };
// One shared point between two paths on the same segment. Position is the
// fraction of the gap between the adjacent plateaus.
struct EnergyCrossing {
    std::string label;
    int segment=0, firstPath=0, secondPath=1;
    double position=.5, energy=0;
    std::optional<Vec> labelOffset; // Caption top center relative to the diamond, in plot points.
    double leaderWidth=.85; // Actual stroke width in points; 0 hides the leader.
};
struct EnergySource {
    std::string path,table,unit="Hartree",quantity="ΔE",referenceState,referencePath;
};
struct EnergyPlot {
    int id=0; Vec p; double width=520,height=320;
    std::string title="Reaction coordinate",unit="kcal mol^{-1}";
    std::string xLabel="Reaction coordinate",yLabel="Energy",xColor="#000000",yColor="#000000";
    std::optional<double> yMin,yMax;
    double axisScale=1;
    double axisFontSize=0,tickFontSize=0,valueFontSize=0,energyLabelFontSize=0; // pt; 0 fits automatically to graph size.
    std::string fontFamily="Arial";int fontFace=-1; // -1 follows the document/preset; 0 regular, 1 bold, 2 italic, 3 bold italic.
    double waveWidth=0,waveGap=-1; // Stroke in pt (0 auto); extra break clearance in pt (-1 auto).
    double legendFontSize=0; // 0 follows automatic tick sizing; explicit sizes are preserved.
    int legendVisibility=0; // Auto, show, hide.
    std::string legendFontFamily; // Empty follows the graph font family.
    int legendFace=-1; // -1 follows the graph font style.
    double stateFontSize=0,xAxisWidth=0,curveWidth=0,structureInkScale=1;
    bool fixedValueFontSize=false; // Sidebar sizes stay fixed; legacy documents retain automatic fitting.
    double yTitleGap=0; // Clearance from the Y title to ticks/axis; 0 chooses a readable automatic gap.
    double valueGap=0,yAxisWidth=0; // Extra energy-label clearance; y-axis width 0 follows the primary curve.
    double xAxisHeadLength=0,xAxisHeadWidth=0,yAxisHeadLength=0,yAxisHeadWidth=0; // In pt; 0 uses automatic dimensions.
    double yTickStep=0; // 0: automatic; positive: spacing in the plot's energy unit.
    std::vector<MechanismStage> stages; // Empty in older documents; editable independently of energy states.
    std::vector<EnergyState> states; std::vector<EnergySeries> series; int mode=3; bool showValues=true;
    bool thinLines=false; // Display preset; stored path widths remain editable in either mode.
    bool connectGaps=false; // Join available values across empty cells without adding data.
    bool showXAxis=true,showYAxis=true;
    bool showYTicks=true,energyAtTop=false;
    bool shortYAxis=false,stackFunctionals=false;
    int referencePath=0; // Source column for stacked comparisons.
    bool yUnitParenthetical=false; // Default is quantity divided by the unit.
    Vec legendOffset; // Offset from the automatic legend position, in points.
    bool boldLevels=false; // Keep plateau strokes at their original weight in thin mode.
    std::vector<EnergyCrossing> crossings;
    double inkScale=1; // Graph and attached structure stroke weight; independent of font size.
    std::string energySymbol; // Empty preserves legacy axis titles; new graphs choose ΔE or ΔG.
    std::optional<EnergySource> source;
    bool profileStyle=false;
};
struct Group { int id=0; std::vector<int> members; bool figurePanel=false; };
enum class MeasurementKind { Distance, Angle };
struct MolecularMeasurement {
    MeasurementKind kind;
    std::vector<int> anchors;
    MolecularValue label;
};
struct Document {
    Style style;
    double figureWidthPt=0,figureHeightPt=0; // 0: ordinary canvas; positive: physical TOC output size.
    bool imagesLocked=false,graphsLocked=false,mechanismsLocked=false;
    bool imagesVisible=true,graphsVisible=true;
    int bondGeometryVersion=1;
    bool isLocked(int id) const;
    std::vector<int> editableIds() const;
    std::vector<Atom> atoms;
    std::vector<Bond> bonds;
    std::vector<Object> objects;
    std::vector<Reaction> reactions;
    std::vector<EnergyPlot> plots;
    std::vector<Group> groups;
    std::vector<MolecularMeasurement> measurements;
    bool showMolecularAnnotations=true;
    // Original CDXML and ids let the writer patch editable objects while
    // retaining unsupported source objects, annotations, and references.
    std::string sourceXml;
    std::set<int> sourceOwned;
    std::set<int> sourceGroups;
    std::vector<std::string> importWarnings;
    int nextId=1;
    int addAtom(Vec p, int element=6);
    int addBond(int a, int b, BondKind kind=BondKind::Single);
    Atom* atom(int id);
    const Atom* atom(int id) const;
    Bond* bond(int id);
    const Bond* bond(int id) const;
    int atomAt(Vec p, double tolerance) const;
    int bondAt(Vec p, double tolerance) const;
    bool validMeasurement(const MolecularMeasurement& annotation) const;
    void pruneMeasurements();
    void eraseAtom(int id);
    void eraseBond(int id);
    void ring(Vec center, int sides, bool alternating=false);
    void attachRing(int atomId,int bondId,int sides,bool alternating=false);
    std::vector<int> component(int atomId) const;
    void translate(const std::vector<int>& ids,Vec delta,bool includeGroups=true);
    void erase(const std::vector<int>& ids);
    std::vector<int> allIds() const;
    void append(const Document& other,Vec delta={});
    void rebaseStructureStyle(const Style& target);
    Document subset(const std::vector<int>& ids) const;
    int hydrogens(int id) const;
    std::vector<std::string> validate() const;
};
struct CleanupReport { int regularRings=0,protectedComponents=0,components=0,referenceComponents=0; };
bool upgradeBondGeometry(Document& d);
CleanupReport cleanStructure(Document& d,const std::vector<int>& selection={},bool preserveProjection=false,bool useReferences=false);
// Keep unselected atoms and the selected attachment atoms fixed.
CleanupReport cleanSelectedStructure(Document& d,const std::vector<int>& selection,bool preserveProjection=false,bool useReferences=false,double degrees=0,double factor=1,bool flipX=false,bool flipY=false);
size_t reactionRow(const Reaction& r,size_t index);
Vec reactionSlot(const Reaction& r,size_t index);
void appendMechanismStage(Reaction& r,bool below=false,size_t source=size_t(-1));
Vec plotAnchor(const EnergyPlot& p,size_t index,bool above);
void optimizeMechanism(Document& d,const std::vector<int>& selection={},bool cyclic=false);
void fillSlot(Document& d,const Document& fragment,int container,size_t index,bool above=false);
Document structureInSlot(const Document& d,int container,size_t index,bool above=false);
// Preserve slot-relative coordinates returned by structureInSlot when applying edits.
void replaceSlotStructure(Document& d,const Document& fragment,int container,size_t index,bool above=false,bool preservePlacement=false);
int collapsePhenyl(Document& d,const std::vector<int>& selection);
int arrangeImportedMechanism(Document& d,const std::vector<int>& selection={},bool preserveLayout=false,bool fromStructures=false);
void addMechanismBranch(Reaction& r,size_t source);
std::vector<int> addBranchArrows(Document& d,Vec top,double height,double length,size_t count,bool left=false,int stemId=0);
void normalizeChemicalLabels(Document& d,const std::vector<int>& selection={});
bool atomLabelHasCharge(const Atom& a);
Document chairTemplate();
Document mechanismDemo();
Document mechanismGuide();
Document catalyticCycleDemo();
Document coordinateDemo();
void applyHouseStyle(Document& d);
std::string symbol(int atomicNumber);
int atomicNumber(const std::string& symbol);
std::string chemicalScripts(const std::string& text);
double chemicalScriptScale(const std::string& text);
int order(BondKind kind);
Vec snapped(Vec start, Vec end, double length, bool free=false);
double defaultBondLength(const Document& d,int atom,BondKind kind=BondKind::Single,int element=6);
double bondLengthScale(int firstElement,int secondElement,BondKind kind);
void setBondKind(Document& d,int bondId,BondKind kind);
void setAtomElement(Document& d,int atomId,int element);
Vec bondEndpoint(const Document& d,int atom,Vec desired,BondKind kind=BondKind::Single,int element=6);
enum class OrbitalKind { S, P, D, Hybrid };
std::vector<int> addOrbital(Document& d,Vec center,Vec tip,OrbitalKind kind=OrbitalKind::P,int phaseStyle=0);
int delocalizeBonds(Document& d,const std::vector<int>& selection);
std::vector<int> scaleStructures(Document& d,const std::vector<int>& selection,double factor,std::optional<Vec> center=std::nullopt);
// Positive angles turn clockwise. By default molecules remain rigid; false
// limits rotation to selected atoms, bond endpoints and explicitly selected groups.
std::vector<int> transformStructures(Document& d,const std::vector<int>& selection,double degrees,bool flipX=false,bool flipY=false,Vec* pivot=nullptr,bool wholeMolecules=true);
enum class AlignMode { Left, CenterX, Right, Top, MiddleY, Bottom, DistributeHorizontal, DistributeVertical, Row, Column };
bool alignObjects(Document& d,const std::vector<int>& selection,AlignMode mode);
bool toggleAromaticDisplay(Document& d,const std::vector<int>& selection);
Document demo();
class History {
    std::vector<Document> undo_, redo_;
public:
    void checkpoint(const Document& d);
    bool undo(Document& d);
    bool redo(Document& d);
    void clear() { undo_.clear(); redo_.clear(); }
};
}
