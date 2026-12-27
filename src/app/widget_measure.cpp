/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#include "widget_measure.h"
#include "app_module.h"
#include "theme.h"
#include "ui_widget_measure.h"

#include "../base/cpp_utils.h"
#include "../gui/gui_document.h"
#include "../measure/measure_tool_brep.h"
#include "../qtcommon/qstring_conv.h"

#include "../base/unit_system.h"
#include <StdSelect_BRepOwner.hxx>
#include <Standard_Version.hxx>
#include <StdSelect_ViewerSelector3d.hxx>
#include <Precision.hxx>
#include <SelectMgr_Filter.hxx>
#include <unordered_map>
#include <cmath>
#include <QtCore/QtDebug>
#include <QtCore/QSettings>
#include <QtGui/QFontDatabase>

namespace Vexo {

namespace {

QString measureLabel(const char* en, const char* zh, const char* fr)
{
    const auto lang = AppModule::get()->languageCode();
    return QString::fromUtf8(lang.startsWith("zh") ? zh : lang.startsWith("fr") ? fr : en);
}

class DistanceSummary : public BaseMeasureDisplay {
public:
    DistanceSummary(IMeasureTool& tool, const GraphicsOwnerPtr& a, const GraphicsOwnerPtr& b)
    {
        try { center = tool.centerDistance(a, b); }
        catch (const IMeasureError&) {} catch (const Standard_Failure&) {}
        try { nearest = tool.minDistance(a, b); }
        catch (const IMeasureError&) {} catch (const Standard_Failure&) {}
        try { maximum = MeasureToolBRep::sampledMaxDistance(a, b); }
        catch (const Standard_Failure&) {}
        if (center.type != MeasureDistance::Type::None && center.value.value() > Precision::Confusion())
            marker = std::make_unique<MeasureDisplayDistance>(center);
    }

    int graphicsObjectsCount() const override { return marker ? marker->graphicsObjectsCount() : 0; }
    GraphicsObjectPtr graphicsObjectAt(int i) const override { return marker->graphicsObjectAt(i); }

    void update(const MeasureDisplayConfig& cfg) override
    {
        if (marker)
            marker->update(cfg);
        auto length = [&](double mm) {
            if (mm < 0.)
                return QString::fromUtf8("—");
            const auto value = UnitSystem::translateLength(mm * Quantity_Millimeter, cfg.lengthUnit);
            return QString::fromStdString(BaseMeasureDisplay::text(value.value, cfg))
                    + " " + QString::fromUtf8(value.strUnit);
        };
        QStringList rows;
        auto add = [&](QString label, double mm) {
            rows << label + "　<b>" + length(mm) + "</b>";
        };
        const bool valid = center.type != MeasureDistance::Type::None;
        add(measureLabel("Center distance", "中心距", "Entraxe"), valid ? center.value.value() : -1.);
        add(measureLabel("Minimum", "最小距离", "Minimum"),
            nearest.type != MeasureDistance::Type::None ? nearest.value.value() : -1.);
        add(measureLabel("Maximum ≈", "最大距离 ≈", "Maximum ≈"), maximum);
        if (valid) {
            rows << measureLabel("Center offsets", "中心距分量", "Écarts des centres");
            const gp_Vec delta(center.pnt1, center.pnt2);
            add("X", std::abs(delta.X()));
            add("Y", std::abs(delta.Y()));
            add("Z", std::abs(delta.Z()));
        }
        setText(rows.join("<br>").toStdString());
    }
private:
    MeasureDistance center, nearest;
    double maximum = -1.;
    std::unique_ptr<MeasureDisplayDistance> marker;
};
using IMeasureToolPtr = std::unique_ptr<IMeasureTool>;

// Get global array of available measurement tool objects
std::vector<IMeasureToolPtr>& getMeasureTools()
{
    static std::vector<IMeasureToolPtr> vecTool;
    return vecTool;
}

// Returns the tool object adapted for the graphics object 'gfxObject' and measure type
// Note: the search is performed in the array returned by getMeasureTools() function
IMeasureTool* findSupportingMeasureTool(const GraphicsObjectPtr& gfxObject, MeasureType measureType)
{
    for (const IMeasureToolPtr& ptr : getMeasureTools()) {
        if (ptr->supports(measureType) && ptr->supports(gfxObject))
            return ptr.get();
    }

    return nullptr;
}

// Helper function to iterate and execute function 'fn' on all the graphics objects owned by a
// measure display
template<typename Function>
void foreachGraphicsObject(const IMeasureDisplay* ptr, Function fn)
{
    if (ptr) {
        const int count = ptr->graphicsObjectsCount();
        for (int i = 0; i < count; ++i)
            fn(ptr->graphicsObjectAt(i));
    }
}

// Overload of the helper function above
template<typename Function>
void foreachGraphicsObject(const std::unique_ptr<IMeasureDisplay>& ptr, Function fn) {
    foreachGraphicsObject(ptr.get(), fn);
}

} // namespace

// Whole-part hits locate candidates but must never become measurements.
class MeasurePickFilter : public SelectMgr_Filter {
public:
    bool IsOk(const GraphicsOwnerPtr& owner) const override
    {
        const auto obj = GraphicsObjectPtr::DownCast(owner->Selectable());
        return obj && (GuiDocument::isAisViewCubeObject(obj) || prepared.count(obj.get()));
    }

    std::unordered_map<const AIS_InteractiveObject*, GraphicsObjectPtr> prepared;
};

WidgetMeasure::WidgetMeasure(GuiDocument* guiDoc, QWidget* parent)
    : QWidget(parent),
      m_ui(new Ui_WidgetMeasure),
      m_guiDoc(guiDoc)
{
    if (getMeasureTools().empty())
        getMeasureTools().push_back(std::make_unique<MeasureToolBRep>());

    m_ui->setupUi(this);
    m_ui->label_Decimals->setText(measureLabel("Decimals", "小数位数", "Décimales"));
    auto decimals = m_ui->combo_Decimals;
    decimals->addItem(measureLabel("Default", "跟随设置", "Par défaut"), -1);
    for (int digits = 0; digits <= 6; ++digits)
        decimals->addItem(QString::number(digits), digits);
    const int saved = QSettings().value("studio/measureDecimals", -1).toInt();
    decimals->setCurrentIndex(qMax(0, decimals->findData(saved)));
    connect(decimals, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, decimals] {
        QSettings().setValue("studio/measureDecimals", decimals->currentData());
        this->onMeasureUnitsChanged();
    });
    m_ui->check_ShowXYZ->setText(measureLabel("Show XYZ on model", "在模型上显示 XYZ", "Afficher XYZ sur le modèle"));
    connect(m_ui->check_ShowXYZ, &QCheckBox::toggled, this, &WidgetMeasure::onMeasureUnitsChanged);
    m_ui->button_ClearMeasure->setText(measureLabel("Clear measurement", "清除测量", "Effacer la mesure"));
    connect(m_ui->button_ClearMeasure, &QPushButton::clicked, this, [this] {
        m_guiDoc->graphicsScene()->clearSelection();
        m_guiDoc->graphicsScene()->redraw();
    });
    m_ui->combo_MeasureType->insertItem(0, measureLabel("Auto", "自动", "Automatique"));
    m_ui->combo_MeasureType->setCurrentIndex(0);
    QObject::connect(
        m_ui->combo_MeasureType, qOverload<int>(&QComboBox::currentIndexChanged),
        this, &WidgetMeasure::onMeasureTypeChanged
    );
    QObject::connect(
        m_ui->combo_LengthUnit, qOverload<int>(&QComboBox::currentIndexChanged),
        this, &WidgetMeasure::onMeasureUnitsChanged
    );
    QObject::connect(
        m_ui->combo_AngleUnit, qOverload<int>(&QComboBox::currentIndexChanged),
        this, &WidgetMeasure::onMeasureUnitsChanged
    );
    QObject::connect(
        m_ui->combo_AreaUnit, qOverload<int>(&QComboBox::currentIndexChanged),
        this, &WidgetMeasure::onMeasureUnitsChanged
    );
    QObject::connect(
        m_ui->combo_VolumeUnit, qOverload<int>(&QComboBox::currentIndexChanged),
        this, &WidgetMeasure::onMeasureUnitsChanged
    );

    // setMeasureOn initializes selection when the panel opens.
    this->updateMessagePanel();
}

WidgetMeasure::~WidgetMeasure()
{
    m_connGraphicsSelectionChanged.disconnect();
    m_connDocumentEntityAdded.disconnect();
    delete m_ui;
}

bool WidgetMeasure::isAutoMeasure() const
{
    return m_ui->combo_MeasureType->currentIndex() == 0;
}

void WidgetMeasure::setMeasureOn(bool on)
{
    m_errorMessage.clear();
    auto gfxScene = m_guiDoc->graphicsScene();
    auto selector = gfxScene->mainSelector();
    if (on) {
#if OCC_VERSION_HEX >= 0x070900
        setProperty("oldPickTolerance", selector->CustomPixelTolerance());
        setProperty("oldDepthType", int(selector->DepthToleranceType()));
        setProperty("oldDepth", selector->DepthTolerance());
        selector->SetPixelTolerance(qRound(devicePixelRatioF()));
        selector->SetDepthTolerance(SelectMgr_TypeOfDepthTolerance_SensitivityFactor, 0.);
#endif
        this->onMeasureTypeChanged(m_ui->combo_MeasureType->currentIndex());
        m_connGraphicsSelectionChanged = gfxScene->signalSelectionChanged.connectSlot(
            &WidgetMeasure::onGraphicsSelectionChanged, this
        );
        m_connDocumentEntityAdded = m_guiDoc->document()->signalEntityAdded.connectSlot(
            &WidgetMeasure::onDocumentEntityAdded, this
        );
    }
    else {
#if OCC_VERSION_HEX >= 0x070900
        selector->SetPixelTolerance(property("oldPickTolerance").toInt());
        selector->SetDepthTolerance(SelectMgr_TypeOfDepthTolerance(property("oldDepthType").toInt()),
                                    property("oldDepth").toDouble());
#endif
        gfxScene->clearSelection();
        resetPicking();
        m_connGraphicsSelectionChanged.disconnect();
        m_connDocumentEntityAdded.disconnect();
    }
}

void WidgetMeasure::addTool(std::unique_ptr<IMeasureTool> tool)
{
    if (tool)
        getMeasureTools().push_back(std::move(tool));
}

MeasureType WidgetMeasure::toMeasureType(int comboBoxId)
{
    switch (comboBoxId - 1) {
    case -1: return MeasureType::MinDistance;
    case 0: return MeasureType::VertexPosition;
    case 1: return MeasureType::CircleCenter;
    case 2: return MeasureType::CircleDiameter;
    case 3: return MeasureType::MinDistance;
    case 4: return MeasureType::CenterDistance;
    case 5: return MeasureType::Angle;
    case 6: return MeasureType::Length;
    case 7: return MeasureType::Area;
    case 8: return MeasureType::BoundingBox;
    }
    return MeasureType::None;
}

LengthUnit WidgetMeasure::toMeasureLengthUnit(int comboBoxId)
{
    switch (comboBoxId) {
    case 0: return LengthUnit::Millimeter;
    case 1: return LengthUnit::Centimeter;
    case 2: return LengthUnit::Meter;
    case 3: return LengthUnit::Inch;
    case 4: return LengthUnit::Foot;
    case 5: return LengthUnit::Yard;
    }
    return {};
}

AngleUnit WidgetMeasure::toMeasureAngleUnit(int comboBoxId)
{
    switch (comboBoxId) {
    case 0: return AngleUnit::Degree;
    case 1: return AngleUnit::Radian;
    }
    return {};
}

AreaUnit WidgetMeasure::toMeasureAreaUnit(int comboBoxId)
{
    switch (comboBoxId) {
    case 0: return AreaUnit::SquareMillimeter;
    case 1: return AreaUnit::SquareCentimeter;
    case 2: return AreaUnit::SquareMeter;
    case 3: return AreaUnit::SquareInch;
    case 4: return AreaUnit::SquareFoot;
    case 5: return AreaUnit::SquareYard;
    }
    return {};
}

VolumeUnit WidgetMeasure::toMeasureVolumeUnit(int comboBoxId)
{
    switch (comboBoxId) {
    case 0: return VolumeUnit::CubicMillimeter;
    case 1: return VolumeUnit::CubicCentimeter;
    case 2: return VolumeUnit::CubicMeter;
    case 3: return VolumeUnit::CubicInch;
    case 4: return VolumeUnit::CubicFoot;
    case 5: return VolumeUnit::Liter;
    case 6: return VolumeUnit::ImperialGallon;
    case 7: return VolumeUnit::USGallon;
    }
    return {};
}

void WidgetMeasure::onMeasureTypeChanged(int id)
{
    // Update widgets visibility
    const MeasureType measureType = WidgetMeasure::toMeasureType(id);
    m_ui->check_ShowXYZ->setVisible(measureType == MeasureType::MinDistance || measureType == MeasureType::CenterDistance);
    const bool measureIsLengthBased = measureType != MeasureType::Angle;
    const bool measureIsAngle = measureType == MeasureType::Angle;
    const bool measureIsArea = measureType == MeasureType::Area;
    const bool measureIsVolume = measureType == MeasureType::BoundingBox;
    // Note: don't call "ui->comboUnit->setVisible(labelUnit->isVisible())" because at this point
    //       QWidget::isVisible() might not be effective(probably needs to process eventloop)
    m_ui->label_LengthUnit->setVisible(measureIsLengthBased && !measureIsArea);
    m_ui->combo_LengthUnit->setVisible(measureIsLengthBased && !measureIsArea);
    m_ui->label_AngleUnit->setVisible(measureIsAngle);
    m_ui->combo_AngleUnit->setVisible(measureIsAngle);
    m_ui->label_AreaUnit->setVisible(measureIsArea || id == 0);
    m_ui->combo_AreaUnit->setVisible(measureIsArea || id == 0);
    m_ui->label_VolumeUnit->setVisible(measureIsVolume);
    m_ui->combo_VolumeUnit->setVisible(measureIsVolume);

    auto gfxScene = m_guiDoc->graphicsScene();

    gfxScene->clearSelection();
    resetPicking();
    m_pickingEnabled = true;
    int count = 0;
    gfxScene->foreachDisplayedObject([&](const GraphicsObjectPtr& obj) {
        if (!m_tool)
            m_tool = findSupportingMeasureTool(obj, measureType);
        ++count;
    });

    // Keep whole-part selection as the spatial index for large assemblies.
    if (m_tool && count >= 64) {
        m_pickFilter = new MeasurePickFilter;
        gfxScene->addSelectionFilter(m_pickFilter);
    }
    else {
        gfxScene->foreachDisplayedObject([this](const GraphicsObjectPtr& obj) {
            if (!GuiDocument::isAisViewCubeObject(obj))
                activatePicking(obj);
        });
    }
    gfxScene->redraw();
    this->updateMessagePanel();
}

void WidgetMeasure::resetPicking()
{
    auto scene = m_guiDoc->graphicsScene();
    auto restore = [scene](const GraphicsObjectPtr& obj) {
        if (!GuiDocument::isAisViewCubeObject(obj)) {
            scene->deactivateObjectSelection(obj);
            scene->activateObjectSelection(obj, 0);
        }
    };
    if (m_pickFilter) {
        scene->removeSelectionFilter(m_pickFilter);
        for (const auto& entry : m_pickFilter->prepared) {
            if (scene->isObjectVisible(entry.second))
                restore(entry.second);
        }
        m_pickFilter.Nullify();
    }
    else if (m_pickingEnabled) {
        scene->foreachDisplayedObject(restore);
    }
    m_pickingEnabled = false;
    m_tool = nullptr;
}

void WidgetMeasure::activatePicking(const GraphicsObjectPtr& obj)
{
    auto scene = m_guiDoc->graphicsScene();
    scene->deactivateObjectSelection(obj);
    if (m_tool && m_tool->supports(obj)) {
        for (auto mode : m_tool->selectionModes(currentMeasureType()))
            scene->activateObjectSelection(obj, mode);
    }
}

void WidgetMeasure::preparePick(int x, int y)
{
    if (!m_pickFilter)
        return;
    const auto selector = m_guiDoc->graphicsScene()->mainSelector();
    selector->Pick(x, y, m_guiDoc->v3dView());
    if (!selector->NbPicked())
        return;
    auto obj = GraphicsObjectPtr::DownCast(selector->Picked(1)->Selectable());
    if (obj && !GuiDocument::isAisViewCubeObject(obj) && m_tool->supports(obj)
            && m_pickFilter->prepared.emplace(obj.get(), obj).second)
        activatePicking(obj);
}

void WidgetMeasure::onMeasureUnitsChanged()
{
    const MeasureDisplayConfig config = this->currentMeasureDisplayConfig();
    const bool changeOverlay = sender() == m_ui->check_ShowXYZ;
    auto scene = m_guiDoc->graphicsScene();
    for (IMeasureDisplayPtr& measure : m_vecMeasureDisplay) {
        if (changeOverlay) {
            foreachGraphicsObject(measure, [scene](const GraphicsObjectPtr& obj) { scene->eraseObject(obj); });
            measure->update(config);
            measure->adaptGraphics(scene->v3dViewer()->Driver());
            foreachGraphicsObject(measure, [scene](const GraphicsObjectPtr& obj) {
                scene->addObject(obj, GraphicsScene::AddObjectDisableSelectionMode);
            });
            continue;
        }
        measure->update(config);
        foreachGraphicsObject(measure, [](const GraphicsObjectPtr& gfxObject) {
            gfxObject->Redisplay();
        });
    }

    m_guiDoc->graphicsScene()->redraw();
    this->updateMessagePanel();
}

MeasureType WidgetMeasure::currentMeasureType() const
{
    return WidgetMeasure::toMeasureType(m_ui->combo_MeasureType->currentIndex());
}

MeasureDisplayConfig WidgetMeasure::currentMeasureDisplayConfig() const
{
    MeasureDisplayConfig cfg;
    cfg.lengthUnit = WidgetMeasure::toMeasureLengthUnit(m_ui->combo_LengthUnit->currentIndex());
    cfg.angleUnit = WidgetMeasure::toMeasureAngleUnit(m_ui->combo_AngleUnit->currentIndex());
    cfg.areaUnit = WidgetMeasure::toMeasureAreaUnit(m_ui->combo_AreaUnit->currentIndex());
    cfg.volumeUnit = WidgetMeasure::toMeasureVolumeUnit(m_ui->combo_VolumeUnit->currentIndex());
    cfg.doubleToStringOptions.locale = AppModule::get()->stdLocale();
    const int digits = m_ui->combo_Decimals->currentData().toInt();
    cfg.doubleToStringOptions.decimalCount = digits < 0 ? AppModule::get()->defaultTextOptions().unitDecimals : digits;
    cfg.doubleToStringOptions.removeTrailingZeroes = digits < 0;
    cfg.showXYZ = m_ui->check_ShowXYZ->isChecked();
    cfg.devicePixelRatio = this->devicePixelRatioF();
    return cfg;
}

void WidgetMeasure::onGraphicsSelectionChanged()
{
    auto gfxScene = m_guiDoc->graphicsScene();
    const std::vector<GraphicsOwnerPtr> vecSelectedOwner_onEntry = m_vecSelectedOwner;
    std::vector<GraphicsOwnerPtr> vecNewSelected;
    std::vector<GraphicsOwnerPtr> vecDeselected;
    {
        // Store currently selected graphics
        std::vector<GraphicsOwnerPtr> vecSelected;
        gfxScene->foreachSelectedOwner([&](const GraphicsOwnerPtr& owner) {
            vecSelected.push_back(owner);
        });

        // Find new selected graphics
        for (const GraphicsOwnerPtr& owner : vecSelected) {
            auto itFound = std::find(m_vecSelectedOwner.begin(), m_vecSelectedOwner.end(), owner);
            if (itFound == m_vecSelectedOwner.end())
                vecNewSelected.push_back(owner);
        }

        // Find deselected graphics
        for (const GraphicsOwnerPtr& owner : m_vecSelectedOwner) {
            auto itFound = std::find(vecSelected.begin(), vecSelected.end(), owner);
            if (itFound == vecSelected.end())
                vecDeselected.push_back(owner);
        }

        m_vecSelectedOwner = std::move(vecSelected);
    }

    // Erase objects associated to deselected graphics
    for (const GraphicsOwnerPtr& owner : vecDeselected) {
        for (auto link = this->findLink(owner); link != nullptr; link = this->findLink(owner)) {
            this->eraseMeasureDisplay(link->measureDisplay);
            this->eraseLink(link);
        }
    }

    m_guiDoc->graphicsScene()->redraw();
    m_errorMessage.clear();

    // Exit if no measure tool available
    if (!m_tool)
        return;

    // Holds MeasureDisplay objects created for new selected graphics
    std::vector<IMeasureDisplayPtr> vecNewMeasureDisplay;

    // Helper to ease addition(registration) of MeasureDisplay object
    auto fnAddMeasureDisplay = [&](
            std::unique_ptr<IMeasureDisplay> ptr,
            std::initializer_list<GraphicsOwnerPtr> listOwner)
    {
        if (ptr) {
            vecNewMeasureDisplay.push_back(std::move(ptr));
            for (const GraphicsOwnerPtr& owner : listOwner)
                this->addLink(owner, vecNewMeasureDisplay.back());
        }
    };

    const MeasureType measureType = this->currentMeasureType();
    if (isAutoMeasure()) {
        // Replace the single-entity annotation when the second selection arrives.
        m_vecLinkGfxOwnerMeasure.clear();
        while (!m_vecMeasureDisplay.empty())
            eraseMeasureDisplay(m_vecMeasureDisplay.back().get());
        if (m_vecSelectedOwner.size() >= 2) {
            const auto& a = m_vecSelectedOwner[m_vecSelectedOwner.size() - 2];
            const auto& b = m_vecSelectedOwner.back();
            fnAddMeasureDisplay(std::make_unique<DistanceSummary>(*m_tool, a, b), { a, b });
        }
        else if (!m_vecSelectedOwner.empty()) {
            const auto& owner = m_vecSelectedOwner.front();
            auto brep = OccHandle<StdSelect_BRepOwner>::DownCast(owner);
            if (brep && brep->HasShape()) {
                try {
                    auto type = MeasureType::VertexPosition;
                    if (brep->Shape().ShapeType() == TopAbs_FACE)
                        type = MeasureType::Area;
                    else if (brep->Shape().ShapeType() == TopAbs_EDGE) {
                        type = MeasureType::CircleDiameter;
                        try { m_tool->circle(owner); }
                        catch (const IMeasureError&) { type = MeasureType::Length; }
                    }
                    const auto value = IMeasureTool_computeValue(*m_tool, type, owner);
                    fnAddMeasureDisplay(BaseMeasureDisplay::createFrom(type, value), { owner });
                } catch (const IMeasureError& err) {
                    m_errorMessage = to_QString(err.message());
                } catch (const Standard_Failure&) {
                    m_errorMessage = measureLabel("Cannot measure", "无法测量", "Mesure impossible");
                }
            }
        }
    }
    else {
        // Create MeasureDisplay objects needing a newly single selected graphics object
        for (const GraphicsOwnerPtr& owner : vecNewSelected) {
            try {
                const MeasureValue value = IMeasureTool_computeValue(*m_tool, measureType, owner);
                if (MeasureValue_isValid(value))
                    fnAddMeasureDisplay(BaseMeasureDisplay::createFrom(measureType, value), { owner });
            } catch (const IMeasureError& err) {
                m_errorMessage = to_QString(err.message());
            }
        }

        // Create MeasureDisplay objects needing currently two selected graphics objects
        if (vecSelectedOwner_onEntry.size() >= 1) {
            for (const GraphicsOwnerPtr& owner : vecNewSelected) {
                const int indexOwner = Cpp::indexInSpan(vecNewSelected, owner);
                const GraphicsOwnerPtr& prevOwner =
                    indexOwner == 0 ?
                        vecSelectedOwner_onEntry.back() :
                        vecNewSelected.at(indexOwner - 1)
                    ;
                try {
                    const MeasureValue value = IMeasureTool_computeValue(*m_tool, measureType, prevOwner, owner);
                    if (MeasureValue_isValid(value))
                        fnAddMeasureDisplay(BaseMeasureDisplay::createFrom(measureType, value), { prevOwner, owner });
                } catch (const IMeasureError& err) {
                    m_errorMessage = to_QString(err.message());
                }
            }
        }

    }
    // Display new measure graphics objects
    auto measureDisplayConfig = this->currentMeasureDisplayConfig();
    for (IMeasureDisplayPtr& measure : vecNewMeasureDisplay) {
        measure->update(measureDisplayConfig);
        measure->adaptGraphics(gfxScene->v3dViewer()->Driver());
        foreachGraphicsObject(measure, [=](const GraphicsObjectPtr& gfxObject) {
            gfxScene->addObject(gfxObject, GraphicsScene::AddObjectDisableSelectionMode);
        });

        m_vecMeasureDisplay.push_back(std::move(measure));
    }

    this->updateMessagePanel();
}

void WidgetMeasure::onDocumentEntityAdded(TreeNodeId entityNodeId)
{
    if (m_pickFilter || !m_tool)
        return;
    m_guiDoc->foreachGraphicsObject(entityNodeId, [this](const GraphicsObjectPtr& obj) {
        activatePicking(obj);
    });
}

void WidgetMeasure::updateMessagePanel()
{
    m_ui->button_ClearMeasure->setEnabled(!m_vecSelectedOwner.empty());
    // Clear message panel
    while (!m_ui->layout_Message->isEmpty()) {
        QLayoutItem* item = m_ui->layout_Message->takeAt(m_ui->layout_Message->count() - 1);
        delete item->widget();
        delete item;
    }

    // Error message takes precedence
    if (!m_errorMessage.isEmpty() || m_vecMeasureDisplay.empty()) {
        auto labelMessage = new QLabel(m_ui->widget_Message);
        labelMessage->setContentsMargins(6, 4, 6, 4);
        m_ui->layout_Message->addWidget(labelMessage);
        const auto msgTextColorRole =
                m_errorMessage.isEmpty() ?
                    Theme::Color::MessageIndicator_InfoText :
                    Theme::Color::MessageIndicator_ErrorText;
        const auto msgBackgroundColorRole =
                m_errorMessage.isEmpty() ?
                    Theme::Color::MessageIndicator_InfoBackground :
                    Theme::Color::MessageIndicator_ErrorBackground;
        labelMessage->setStyleSheet(
                    QString("QLabel { color: %1; background-color: %2; border-radius: 4px }")
                    .arg(vexoTheme()->color(msgTextColorRole).name(),
                         vexoTheme()->color(msgBackgroundColorRole).name())
        );
        const QString msg = m_errorMessage.isEmpty() ? tr("Select entities to measure") : m_errorMessage;
        labelMessage->setText(msg);
    }
    else {
        // The font to be used for measure results
        const QFont fontResult = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        // Helper function to add the text of an IMeasureDisplay object in the message panel
        auto fnAddMeasureText = [=](const IMeasureDisplayPtr& measure) {
            auto label = new QLabel(to_QString(measure->text()), m_ui->widget_Message);
            label->setFont(fontResult);
            m_ui->layout_Message->addWidget(label);
        };

        // Add measure texts to the message panel
        for (const IMeasureDisplayPtr& measure : m_vecMeasureDisplay)
            fnAddMeasureText(measure);

        // Handle the case where there are many measures and sum is a supported operation
        if (m_vecMeasureDisplay.size() > 1) {
            auto sumMeasure = BaseMeasureDisplay::createEmptySum(this->currentMeasureType());
            if (sumMeasure && sumMeasure->isSumSupported()) {
                for (const IMeasureDisplayPtr& measure : m_vecMeasureDisplay)
                    sumMeasure->sumAdd(*measure);

                sumMeasure->update(this->currentMeasureDisplayConfig());
                fnAddMeasureText(sumMeasure);
            }
        }
    }

    if (isAutoMeasure() && m_vecSelectedOwner.size() < 2)
        m_ui->layout_Message->addWidget(new QLabel(measureLabel(
            "Shift + click to add a second entity", "按住 Shift 点击第二个元素", "Maj + clic pour ajouter un élément")));
}

void WidgetMeasure::eraseMeasureDisplay(const IMeasureDisplay* measure)
{
    if (!measure)
        return;

    auto it = std::find_if(
                m_vecMeasureDisplay.begin(),
                m_vecMeasureDisplay.end(),
                [=](const IMeasureDisplayPtr& ptr) { return ptr.get() == measure; }
    );
    if (it != m_vecMeasureDisplay.end()) {
        foreachGraphicsObject(measure, [=](const GraphicsObjectPtr& gfxObject) {
            m_guiDoc->graphicsScene()->eraseObject(gfxObject);
        });

        m_vecMeasureDisplay.erase(it);
    }
}

void WidgetMeasure::addLink(const GraphicsOwnerPtr& owner, const IMeasureDisplayPtr& measure)
{
    if (owner && measure) {
        m_vecLinkGfxOwnerMeasure.push_back({ owner, measure.get() });
    }
}

void WidgetMeasure::eraseLink(const GraphicsOwner_MeasureDisplay* link)
{
    if (!link)
        return;

    m_vecLinkGfxOwnerMeasure.erase(m_vecLinkGfxOwnerMeasure.begin() + (link - &m_vecLinkGfxOwnerMeasure.front()));
}

const WidgetMeasure::GraphicsOwner_MeasureDisplay* WidgetMeasure::findLink(const GraphicsOwnerPtr& owner) const
{
    auto itFound = std::find_if(
        m_vecLinkGfxOwnerMeasure.begin(),
        m_vecLinkGfxOwnerMeasure.end(),
        [=](const GraphicsOwner_MeasureDisplay& link) { return link.gfxOwner == owner; }
    );
    return itFound != m_vecLinkGfxOwnerMeasure.end() ? &(*itFound) : nullptr;
}

} // namespace Vexo
