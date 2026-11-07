#pragma once
#include "ThermalBaseline.h"

class ThermalLearning {
public:
    ThermalRLS adaptive;
    ThermalBaseline baseline;
    uint32_t baselineSkipped=0;
    unsigned baselineQuarantineLeft=0;
    bool observe(uint32_t now,double temperature,bool commandedOn,bool valid=true) {
        if (!adaptive.observe(now,temperature,commandedOn,valid)) return false;
        const auto state=adaptive.status(now);
        if (state.change!=ThermalRLS::Change::None && state.change!=lastChange_)
            baselineQuarantineLeft=120; // One hour: keep a brief open window out of defaults.
        lastChange_=state.change;
        const bool quarantined=baselineQuarantineLeft>0;
        if (baselineQuarantineLeft) --baselineQuarantineLeft;
        // Keep sudden transients out of the long-term defaults. Sustained new
        // conditions eventually become baseline data once adaptation settles.
        if (!quarantined && !state.adapting && state.change==ThermalRLS::Change::None &&
            (state.updates<40 || std::fabs(state.residualC)<0.06))
            baseline.observe(adaptive.trainingSample());
        else if (baselineSkipped<UINT32_MAX) ++baselineSkipped;
        return true;
    }
    bool restore(const ThermalBaseline::Snapshot &saved) {
        if (!baseline.restore(saved)) return false;
        const auto s=baseline.status();
        if (s.ready) adaptive.seed(s.lossPerMinute,s.heatCPerMinute,s.driftCPerMinute);
        return true;
    }
private:
    ThermalRLS::Change lastChange_=ThermalRLS::Change::None;
};
