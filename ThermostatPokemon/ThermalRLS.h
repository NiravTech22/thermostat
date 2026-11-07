#pragma once
#include <cmath>
#include <cstdint>

// Header-only C++11; no Arduino libraries, allocation, network or actuator access.
// Feed fresh temperatures and the CURRENT heater command every <= 2 seconds,
// and also immediately whenever that command changes.
class ThermalRLS {
public:
    enum class Change { None, UnexpectedCooling, UnexpectedWarming };
    struct Status {
        uint32_t updates;
        bool ready, fresh, adapting;
        Change change;
        double temperatureC, lossPerMinute, heatCPerMinute, driftCPerMinute;
        double residualC, duty, lambda;
    };
    struct TrainingSample { double phi[3],deltaC,seconds,duty; };
    const TrainingSample &trainingSample() const { return training_; }
    // A saved baseline is only a starting estimate; readiness still needs fresh data.
    void seed(double loss,double heat,double drift) {
        if (loss>=0.0001 && loss<=0.5 && heat>=0 && heat<=2 &&
            std::isfinite(drift) && std::fabs(drift)<=2) {
            theta_[0]=-10*loss; theta_[1]=heat; theta_[2]=drift;
        }
    }

    ThermalRLS() { reset(); }
    void reset() {
        // dT/dt = -loss*(T-22) + heat*u + drift, t in minutes.
        theta_[0] = -0.10; theta_[1] = 0.10; theta_[2] = 0.0;
        for (int i=0;i<3;++i) for (int j=0;j<3;++j) {
            p_[i][j] = i==j ? 100.0 : 0.0;
            g_[i][j] = 0.0;
        }
        updates_=0; started_=fresh_=false; lastMs_=startMs_=0;
        filtered_=startT_=onMs_=filteredOn_=filteredOnMs_=residual_=duty_=0.0;
        previousOn_=false; variance_=0.0004; lambda_=0.99;
        negative_=positive_=stable_=fastLeft_=0; change_=Change::None;
    }

    // Returns true only when a complete ~30-second interval was learned.
    // valid=false means sensor/control fault or untrustworthy heater command.
    // Faults and gaps discard the partial interval, never invent missing data.
    bool observe(uint32_t nowMs, double temperatureC, bool heaterOn, bool valid=true) {
        if (!valid || !std::isfinite(temperatureC) || temperatureC < -20.0 || temperatureC > 60.0) {
            breakInterval(); return false;
        }
        if (!started_) { beginInterval(nowMs, temperatureC, heaterOn); return false; }
        const uint32_t dt = nowMs-lastMs_; // unsigned subtraction handles millis rollover
        if (dt>2000U) {
            breakInterval(); beginInterval(nowMs,temperatureC,heaterOn); return false;
        }
        if (dt==0) { previousOn_=heaterOn; return false; }
        // Five-second low-pass filter reduces ADC noise; not used by safety control.
        const double decay=std::exp(-double(dt)/5000.0);
        filtered_ += (1.0-decay)*(temperatureC-filtered_);
        // Apply the SAME filter to input so filtering does not bias heater gain/loss.
        const double u=previousOn_?1.0:0.0;
        filteredOnMs_ += u*dt+(filteredOn_-u)*5000.0*(1.0-decay);
        filteredOn_=u+(filteredOn_-u)*decay;
        if (previousOn_) onMs_ += dt;
        previousOn_=heaterOn; lastMs_=nowMs;
        const uint32_t elapsed=nowMs-startMs_;
        if (elapsed<30000U) return false;
        const double minutes=double(elapsed)/60000.0;
        duty_=onMs_/elapsed;
        const double x=(startT_-22.0)/10.0;
        const double phi[3]={x*minutes,(filteredOnMs_/elapsed)*minutes,minutes};
        const double y=filtered_-startT_;
        // Reject implausible steps (> 1 C/min), including sensor spikes.
        // Very fast genuine changes are also excluded from this simple room model.
        if (std::fabs(y)/minutes>1.0) { breakInterval(); return false; }
        residual_=y-dot(theta_,phi);
        detectChange(residual_);
        lambda_=fastLeft_ ? 0.95 : 0.99;
        if (fastLeft_) --fastLeft_;
        const double forget=std::pow(lambda_,double(elapsed)/30000.0);
        if (!fit(phi,y,forget)) { reset(); return false; }
        training_={{phi[0],phi[1],phi[2]},y,double(elapsed)/1000.0,duty_};
        const double v[3]={x,duty_,1.0};
        for (int i=0;i<3;++i) for (int j=0;j<3;++j)
            g_[i][j]=0.99*g_[i][j]+v[i]*v[j];
        if (updates_<UINT32_MAX) ++updates_;
        fresh_=true;
        startMs_=nowMs; startT_=filtered_; onMs_=filteredOnMs_=0.0;
        return true;
    }

    Status status(uint32_t nowMs) const {
        const bool fresh=fresh_ && started_ && uint32_t(nowMs-lastMs_)<=2000U;
        return {updates_,fresh && identifiable() && physical(),fresh,
            fastLeft_>0,change_,filtered_,-theta_[0]/10.0,theta_[1],theta_[2],
            residual_,duty_,lambda_};
    }

    // Constant future heater command, at most 10 minutes; NAN until usable.
    // This is advisory, not a prediction of residual radiator/element heat.
    double predictC(uint32_t nowMs, double currentC, bool heaterOn, double minutes=5.0) const {
        if (!status(nowMs).ready || !std::isfinite(currentC) ||
            !std::isfinite(minutes) || minutes<0 || minutes>10) return NAN;
        const double loss=-theta_[0]/10.0;
        const double rate=-loss*(currentC-22.0)+theta_[1]*(heaterOn?1.0:0.0)+theta_[2];
        return currentC+rate*(-std::expm1(-loss*minutes))/loss;
    }

private:
    TrainingSample training_{};
    double theta_[3],p_[3][3],g_[3][3];
    uint32_t updates_,lastMs_,startMs_;
    bool started_,fresh_,previousOn_;
    double filtered_,startT_,onMs_,filteredOn_,filteredOnMs_,residual_,duty_,variance_,lambda_;
    unsigned negative_,positive_,stable_,fastLeft_;
    Change change_;
    static double dot(const double a[3],const double b[3]) {
        return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
    }
    void breakInterval() {
        started_=fresh_=false; onMs_=filteredOnMs_=0;
        negative_=positive_=stable_=fastLeft_=0; change_=Change::None;
    }
    void beginInterval(uint32_t now,double t,bool on) {
        started_=true; fresh_=false; lastMs_=startMs_=now;
        filtered_=startT_=t; previousOn_=on; onMs_=filteredOnMs_=0;
        filteredOn_=on?1.0:0.0;
    }
    bool physical() const {
        const double k=-theta_[0]/10.0;
        return std::isfinite(k) && k>=0.0001 && k<=0.5 &&
            std::isfinite(theta_[1]) && theta_[1]>=0 && theta_[1]<=2 &&
            std::isfinite(theta_[2]) && std::fabs(theta_[2])<=2;
    }
    bool identifiable() const {
        // Require recent on AND off experience, temperature spread and regressors
        // that are not nearly collinear. This is a heuristic, not a guarantee.
        const double n=g_[2][2];
        if (updates_<40 || n<20 || g_[1][2]<10 || n-g_[1][2]<10) return false;
        const double mx=g_[0][2]/n,mu=g_[1][2]/n;
        const double vx=g_[0][0]/n-mx*mx,vu=g_[1][1]/n-mu*mu;
        const double cov=g_[0][1]/n-mx*mu;
        return vx>0.0001 && vu>0.02 && vx*vu-cov*cov>0.02*vx*vu;
    }
    void detectChange(double error) {
        const double threshold=std::fmax(0.06,3.0*std::sqrt(variance_));
        const bool armed=updates_>=40;
        negative_=armed && error < -threshold ? negative_+1 : 0;
        positive_=armed && error > threshold ? positive_+1 : 0;
        if (negative_>=3 || positive_>=3) {
            const Change detected=negative_>=3 ? Change::UnexpectedCooling : Change::UnexpectedWarming;
            if (change_!=detected) {
                // Re-open learning after a sustained change, not one noisy sample.
                for (int i=0;i<3;++i) for (int j=0;j<3;++j) {
                    p_[i][j]=i==j?100.0:0.0;
                    g_[i][j]=0.0;
                }
            }
            change_=detected; fastLeft_=20; stable_=0;
            negative_=positive_=0;
        }
        if (std::fabs(error)<threshold) {
            if (++stable_>=6) change_=Change::None;
            variance_=0.98*variance_+0.02*error*error;
        } else { stable_=0; }
    }
    bool fit(const double phi[3],double y,double forgetting) {
        double q[3]={0,0,0};
        for (int i=0;i<3;++i) for (int j=0;j<3;++j) q[i]+=p_[i][j]*phi[j];
        const double denominator=forgetting+dot(phi,q);
        if (!std::isfinite(denominator) || denominator<=0) return false;
        const double error=y-dot(theta_,phi);
        for (int i=0;i<3;++i) {
            theta_[i]+=q[i]/denominator*error;
            if (!std::isfinite(theta_[i])) return false;
        }
        // q computed from the OLD P; symmetric rank-one update in double precision.
        for (int i=0;i<3;++i) for (int j=i;j<3;++j) {
            const double value=(p_[i][j]-q[i]*q[j]/denominator)/forgetting;
            if (!std::isfinite(value)) return false;
            p_[i][j]=p_[j][i]=value;
        }
        // Limit covariance wind-up during long periods without excitation.
        const double trace=p_[0][0]+p_[1][1]+p_[2][2];
        if (trace>10000) for (int i=0;i<3;++i) for (int j=0;j<3;++j)
            p_[i][j]*=10000/trace;
        // Cholesky check: covariance must remain positive definite.
        double l[3][3]={};
        for (int i=0;i<3;++i) for (int j=0;j<=i;++j) {
            double v=p_[i][j];
            for (int k=0;k<j;++k) v-=l[i][k]*l[j][k];
            if (i==j) { if (!(v>0)) return false; l[i][j]=std::sqrt(v); }
            else l[i][j]=v/l[j][j];
        }
        return true;
    }
};
