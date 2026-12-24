#pragma once

#include "../base/task_progress.h"
#include <APIHeaderSection_MakeHeader.hxx>
#include <STEPCAFControl_Reader.hxx>
#include <STEPControl_ActorRead.hxx>
#include <XSControl_TransferReader.hxx>
#include <XCAFDoc_DocumentTool.hxx>
#include <Transfer_TransientProcess.hxx>
#include <Interface_EntityIterator.hxx>
#include <StepShape_AdvancedBrepShapeRepresentation.hxx>
#include <StepShape_ManifoldSurfaceShapeRepresentation.hxx>
#include <StepShape_ShellBasedSurfaceModel.hxx>
#include <StepShape_ManifoldSolidBrep.hxx>
#include <StepShape_ConnectedFaceSet.hxx>
#include <StepRepr_ShapeAspect.hxx>
#include <StepShape_TopologicalRepresentationItem.hxx>
#include <StepData_StepModel.hxx>
#include <Interface_HGraph.hxx>
#include <DESTEP_Parameters.hxx>
#include <UnitsMethods.hxx>
#include <Transfer_Binder.hxx>
#include <algorithm>
#include <atomic>
#include <future>
#include <thread>
#include <vector>

namespace Vexo::IO::Private {

// STEPControl_ActorRead reuses existing item bindings when assembling products.
// Prepare only manifold items here. Leave placement, assembly and all XCAF
// operations to the original reader, on the importing thread.
inline void prepareStepBreps(STEPCAFControl_Reader& caf, const Handle(TDocStd_Document)& doc,
                             TaskProgress* progress)
{
    const unsigned workers = std::min(8u, std::thread::hardware_concurrency());
    if (workers < 2) return;
    auto& reader = caf.ChangeReader();
    const auto model = reader.StepModel();
    const auto graph = reader.WS()->HGraph();
    const auto transfer = reader.WS()->TransferReader();
    if (!transfer) return;
    const auto target = transfer->TransientProcess();
    if (!graph || !target || target->NbMapped() || !model->InternalParameters.ReadProductMode)
        return;

    // Limit this path to tested Creo exports. I-DEAS and non-manifold models
    // require additional context from the enclosing product.
    const auto version = APIHeaderSection_MakeHeader(model).PreprocessorVersion();
    if (!version || version->Search("CREO PARAMETRIC") != 1) return;

    struct Job {
        Handle(StepShape_ShapeRepresentation) rep;
        Handle(StepGeom_GeometricRepresentationItem) item;
        int weight;
        Handle(Transfer_TransientProcess) result;
    };
    std::vector<Job> jobs;
    std::vector<unsigned char> seen(model->NbEntities() + 1);
    for (int i = 1; i <= model->NbEntities(); ++i) {
        const auto& entity = model->Value(i);
        if (!entity || entity->IsKind(STANDARD_TYPE(StepRepr_ShapeAspect))) return;
        auto rep = Handle(StepShape_ShapeRepresentation)::DownCast(entity);
        if (!rep || !rep->Items() || !rep->ContextOfItems()) continue;
        for (int j = 1; j <= rep->NbItems(); ++j) {
            auto item = rep->ItemsValue(j);
            auto solid = Handle(StepShape_ManifoldSolidBrep)::DownCast(item);
            auto shells = Handle(StepShape_ShellBasedSurfaceModel)::DownCast(item);
            if (!solid && !shells) continue;
            const int id = model->Number(item);
            if (id <= 0 || seen[id]) return;
            seen[id] = 1;
            if (solid && solid->Outer() && solid->Outer()->CfsFaces()
                    && rep->IsKind(STANDARD_TYPE(StepShape_AdvancedBrepShapeRepresentation)))
                jobs.push_back({rep, solid, solid->Outer()->NbCfsFaces(), {}});
            else if (shells && shells->SbsmBoundary()
                    && rep->IsKind(STANDARD_TYPE(StepShape_ManifoldSurfaceShapeRepresentation)))
                jobs.push_back({rep, shells, shells->NbSbsmBoundary(), {}});
            else
                return;
        }
    }
    if (jobs.size() < 32 || TaskProgress::isAbortRequested(progress)) return;
    // Do not allow two workers to walk the same shell, face, edge or vertex.
    // Geometry (e.g. a common direction) may still be referenced by both.
    std::vector<Handle(Standard_Transient)> pending;
    std::vector<int> owner(seen.size());
    int index = 0;
    for (const auto& job : jobs) {
        if (TaskProgress::isAbortRequested(progress)) return;
        ++index;
        pending.push_back(job.item);
        while (!pending.empty()) {
            auto refs = graph->Graph().Shareds(pending.back());
            pending.pop_back();
            for (refs.Start(); refs.More(); refs.Next()) {
                const auto& part = refs.Value();
                if (!part || !part->IsKind(STANDARD_TYPE(StepShape_TopologicalRepresentationItem)))
                    continue;
                const int id = model->Number(part);
                if (id <= 0 || (owner[id] && owner[id] != index)) return;
                if (!owner[id]) {
                    owner[id] = index;
                    pending.push_back(part);
                }
            }
        }
    }
    std::sort(jobs.begin(), jobs.end(), [](const Job& a, const Job& b) {
        return a.weight > b.weight;
    });

    double unit = 1.;
    if (!XCAFDoc_DocumentTool::GetLengthUnit(doc, unit, UnitsMethods_LengthUnit_Millimeter)) {
        XSAlgo_ShapeProcessor::PrepareForTransfer();
        unit = UnitsMethods::GetCasCadeLengthUnit();
    }
    model->SetLocalLengthUnit(unit);
    auto flags = reader.GetShapeProcessFlags();
    if (!flags.second) flags.first.set(ShapeProcess::Operation::FixShape);
    const auto params = reader.GetShapeFixParameters();
    std::atomic_size_t next{0};
    auto worker = [&] {
        Handle(STEPControl_ActorRead) actor = new STEPControl_ActorRead(model);
        if (params.IsEmpty())
            actor->SetShapeFixParameters(DESTEP_Parameters::GetDefaultShapeFixParameters());
        else
            actor->SetShapeFixParameters(params);
        actor->SetProcessingFlags(flags.first);
        while (!TaskProgress::isAbortRequested(progress)) {
            const size_t i = next++;
            if (i >= jobs.size()) break;
            auto& job = jobs[i];
            Handle(Transfer_TransientProcess) tp = new Transfer_TransientProcess(100);
            tp->SetGraph(graph);
            StepData_Factors factors;
            factors.SetCascadeUnit(unit);
            actor->PrepareUnits(job.rep, tp, factors);
            const auto binder = actor->TransferShape(job.item, tp, factors);
            if (binder && binder->HasResult()) job.result = tp;
        }
    };
    try {
        std::vector<std::future<void>> tasks;
        for (unsigned i = 0; i < workers; ++i)
            tasks.push_back(std::async(std::launch::async, worker));
        for (auto& task : tasks) task.get();
    }
    catch (const Standard_Failure&) { return; }
    catch (const std::system_error&) { return; }

    // Check every binding before modifying the session. Shared subshapes must
    // be translated together by the normal reader, never arbitrarily deduplicated.
    std::fill(seen.begin(), seen.end(), 0);
    for (const auto& job : jobs) {
        const auto& tp = job.result;
        if (!tp || TaskProgress::isAbortRequested(progress)) return;
        for (int i = 1; i <= tp->NbMapped(); ++i) {
            if (!tp->MapItem(i)) continue;
            const int id = model->Number(tp->Mapped(i));
            if (id <= 0 || seen[id]) return;
            seen[id] = 1;
        }
    }
    for (auto& job : jobs) {
        auto& tp = job.result;
        for (int i = 1; i <= tp->NbMapped(); ++i)
            if (tp->MapItem(i)) target->Bind(tp->Mapped(i), tp->MapItem(i));
        tp.Nullify();
    }
}
}
