#include "fatigue_ml_model.h"

// Representasi probabilitas daun pohon keputusan: [P(LOW), P(MODERATE), P(HIGH)]
struct LeafProbs {
    float p_low;
    float p_mod;
    float p_high;
};

// Pohon 1: Spesialis Beban Kardiovaskular & Tren Kenaikan HR (Cardiac Drift)
static LeafProbs evalTree1_CardiacDrift(const FatigueFeatureVector& f) {
    if (f.hr_mean < 98.0f) {
        if (f.hr_delta < 4.5f) {
            return {0.88f, 0.10f, 0.02f};
        } else {
            return {0.55f, 0.38f, 0.07f};
        }
    } else if (f.hr_mean < 122.0f) {
        if (f.hr_delta >= 5.0f && f.movement_intensity < 1.5f) {
            return {0.10f, 0.65f, 0.25f};
        } else if (f.movement_intensity >= 2.2f) {
            // HR naik karena kerja fisik aktif -> bukan kelelahan tinggi
            return {0.52f, 0.40f, 0.08f};
        } else {
            return {0.25f, 0.58f, 0.17f};
        }
    } else {
        // HR Mean >= 122 BPM
        if (f.hr_delta >= 4.0f && f.movement_intensity < 1.5f) {
            return {0.02f, 0.12f, 0.86f};
        } else if (f.movement_intensity >= 2.5f) {
            return {0.22f, 0.56f, 0.22f};
        } else {
            return {0.04f, 0.20f, 0.76f};
        }
    }
}

// Pohon 2: Spesialis Rasio Beban Jantung vs Efisiensi Gerak (Cardiac Cost Index)
static LeafProbs evalTree2_CardiacCost(const FatigueFeatureVector& f) {
    // Cardiac Cost tinggi terjadi ketika HR tinggi namun gerak tubuh melambat/lesu
    float cardiacCost = f.hr_mean / (1.0f + f.movement_intensity);

    if (f.hr_mean < 95.0f) {
        return {0.90f, 0.08f, 0.02f};
    }

    if (cardiacCost >= 82.0f) {
        if (f.movement_intensity < 1.0f) {
            return {0.02f, 0.10f, 0.88f};
        } else {
            return {0.08f, 0.32f, 0.60f};
        }
    } else if (cardiacCost >= 52.0f) {
        return {0.18f, 0.62f, 0.20f};
    } else {
        // Cardiac cost rendah (HR tinggi sebanding dengan intensitas gerak tinggi)
        return {0.58f, 0.36f, 0.06f};
    }
}

// Pohon 3: Spesialis Stabilitas Motorik & Variabilitas Sinyal
static LeafProbs evalTree3_MotorStability(const FatigueFeatureVector& f) {
    if (f.hr_mean < 100.0f) {
        return {0.86f, 0.11f, 0.03f};
    }

    if (f.hr_mean >= 124.0f && f.gyro_rms < 0.45f) {
        // Detak jantung sangat tinggi saat rotasi lengan minimal (kelelahan statis/lesu)
        return {0.03f, 0.15f, 0.82f};
    } else if (f.hr_mean >= 112.0f && f.acc_std < 0.65f) {
        return {0.08f, 0.34f, 0.58f};
    } else if (f.gyro_rms >= 0.85f) {
        // Gerakan lengan dinamis dan bertenaga
        return {0.48f, 0.44f, 0.08f};
    } else {
        return {0.24f, 0.58f, 0.18f};
    }
}

void predictFatigueEdgeML(const FatigueFeatureVector& features, EdgeMlPrediction& outPred) {
    uint32_t startUs = micros();

    LeafProbs t1 = evalTree1_CardiacDrift(features);
    LeafProbs t2 = evalTree2_CardiacCost(features);
    LeafProbs t3 = evalTree3_MotorStability(features);

    // Soft-voting ensemble dari 3 pohon keputusan
    outPred.prob_low = (t1.p_low + t2.p_low + t3.p_low) / 3.0f;
    outPred.prob_moderate = (t1.p_mod + t2.p_mod + t3.p_mod) / 3.0f;
    outPred.prob_high = (t1.p_high + t2.p_high + t3.p_high) / 3.0f;

    // Skor kelelahan kontinu [0.00 - 1.00] berbasis ekspektasi probabilitas kelas
    outPred.fatigue_score = (0.12f * outPred.prob_low) +
                            (0.55f * outPred.prob_moderate) +
                            (0.95f * outPred.prob_high);

    if (outPred.prob_high >= outPred.prob_moderate && outPred.prob_high >= outPred.prob_low) {
        outPred.label = "HIGH";
    } else if (outPred.prob_moderate >= outPred.prob_low) {
        outPred.label = "MODERATE";
    } else {
        outPred.label = "LOW";
    }

    outPred.inference_time_us = micros() - startUs;
}