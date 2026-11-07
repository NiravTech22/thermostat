#pragma once
#include "ThermalRLS.h"
#include <cstddef>
#include <cstring>

// Slow weighted linear regression using accumulated normal equations, not RLS.
// Half-life: three days of accepted operating data. No wall clock required.
class ThermalBaseline {
public:
    struct Snapshot {
        uint32_t version,updates;
        double gram[3][3],rhs[3],acceptedSeconds,onSeconds,offSeconds;
        uint32_t checksum;
    };
    struct Status {
        bool ready;
        uint32_t updates;
        double acceptedHours,lossPerMinute,heatCPerMinute,driftCPerMinute;
    };
    ThermalBaseline() { reset(); }
    void reset() { std::memset(&data_,0,sizeof(data_)); data_.version=1; solve(); }
    void observe(const ThermalRLS::TrainingSample &s) {
        if (!std::isfinite(s.deltaC) || !std::isfinite(s.seconds) ||
            s.seconds<30 || s.seconds>32 || !std::isfinite(s.duty) || s.duty<0 || s.duty>1) return;
        for (double p:s.phi) if (!std::isfinite(p)) return;
        const double decay=std::exp(-0.6931471805599453*s.seconds/(3*86400.0));
        for (int i=0;i<3;++i) {
            data_.rhs[i]=decay*data_.rhs[i]+s.phi[i]*s.deltaC;
            for (int j=0;j<3;++j)
                data_.gram[i][j]=decay*data_.gram[i][j]+s.phi[i]*s.phi[j];
        }
        data_.acceptedSeconds+=s.seconds;
        data_.onSeconds=decay*data_.onSeconds+s.seconds*s.duty;
        data_.offSeconds=decay*data_.offSeconds+s.seconds*(1-s.duty);
        if (data_.updates<UINT32_MAX) ++data_.updates;
        solve();
    }
    Status status() const {
        return {usable_,data_.updates,data_.acceptedSeconds/3600.0,
            -theta_[0]/10.0,theta_[1],theta_[2]};
    }
    double predictC(double t,bool on,double minutes=5) const {
        if (!usable_ || !std::isfinite(t) || !std::isfinite(minutes) || minutes<0 || minutes>10) return NAN;
        const double loss=-theta_[0]/10;
        return t+(-loss*(t-22)+theta_[1]*(on?1:0)+theta_[2])*(-std::expm1(-loss*minutes))/loss;
    }
    Snapshot snapshot() const {
        Snapshot result{};
        result.version=data_.version; result.updates=data_.updates;
        std::memcpy(result.gram,data_.gram,sizeof(result.gram));
        std::memcpy(result.rhs,data_.rhs,sizeof(result.rhs));
        result.acceptedSeconds=data_.acceptedSeconds;
        result.onSeconds=data_.onSeconds; result.offSeconds=data_.offSeconds;
        result.checksum=checksum(result);
        return result;
    }
    bool restore(const Snapshot &saved) {
        if (saved.version!=1 || saved.checksum!=checksum(saved) || saved.updates==0 ||
            !std::isfinite(saved.acceptedSeconds) || saved.acceptedSeconds<30 ||
            !std::isfinite(saved.onSeconds) || saved.onSeconds<0 ||
            !std::isfinite(saved.offSeconds) || saved.offSeconds<0) return false;
        for (int i=0;i<3;++i) {
            if (!std::isfinite(saved.rhs[i]) || saved.gram[i][i]<0) return false;
            for (int j=0;j<3;++j)
                if (!std::isfinite(saved.gram[i][j]) || saved.gram[i][j]!=saved.gram[j][i]) return false;
        }
        data_=saved; solve(); return true;
    }
private:
    Snapshot data_{};
    double theta_[3]{};
    bool usable_=false;
    static uint32_t checksum(const Snapshot &s) {
        // Explicit fields only: checksum independent of struct padding.
        uint32_t hash=2166136261u;
        auto add=[&](const void *ptr,size_t size) {
            const auto *bytes=static_cast<const unsigned char *>(ptr);
            for (size_t i=0;i<size;++i) { hash^=bytes[i]; hash*=16777619u; }
        };
        add(&s.version,sizeof(s.version)); add(&s.updates,sizeof(s.updates));
        add(s.gram,sizeof(s.gram)); add(s.rhs,sizeof(s.rhs));
        add(&s.acceptedSeconds,sizeof(double)); add(&s.onSeconds,sizeof(double)); add(&s.offSeconds,sizeof(double));
        return hash;
    }
    void solve() {
        usable_=false;
        double a[3][4]{};
        for (int i=0;i<3;++i) {
            for (int j=0;j<3;++j) a[i][j]=data_.gram[i][j]+(i==j?1e-6:0.0);
            a[i][3]=data_.rhs[i];
        }
        // Pivoted 3x3 solve, tiny ridge for numerical stability.
        for (int k=0;k<3;++k) {
            int pivot=k;
            for (int i=k+1;i<3;++i) if (std::fabs(a[i][k])>std::fabs(a[pivot][k])) pivot=i;
            if (std::fabs(a[pivot][k])<1e-12) return;
            if (pivot!=k) for (int j=k;j<4;++j) { double tmp=a[k][j];a[k][j]=a[pivot][j];a[pivot][j]=tmp; }
            for (int i=k+1;i<3;++i) {
                const double factor=a[i][k]/a[k][k];
                for (int j=k;j<4;++j) a[i][j]-=factor*a[k][j];
            }
        }
        for (int i=2;i>=0;--i) {
            double value=a[i][3];
            for (int j=i+1;j<3;++j) value-=a[i][j]*theta_[j];
            theta_[i]=value/a[i][i];
            if (!std::isfinite(theta_[i])) return;
        }
        const double n=data_.gram[2][2];
        if (data_.updates<120 || n<=0 || data_.onSeconds<600 || data_.offSeconds<600) return;
        const double mx=data_.gram[0][2]/n,mu=data_.gram[1][2]/n;
        const double vx=data_.gram[0][0]/n-mx*mx,vu=data_.gram[1][1]/n-mu*mu;
        const double cov=data_.gram[0][1]/n-mx*mu;
        const double loss=-theta_[0]/10;
        usable_=vx>0.0001 && vu>0.02 && vx*vu-cov*cov>0.02*vx*vu &&
            loss>=0.0001 && loss<=0.5 && theta_[1]>=0 && theta_[1]<=2 && std::fabs(theta_[2])<=2;
    }
};
