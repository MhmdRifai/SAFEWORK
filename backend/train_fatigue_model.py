"""
Skrip Pelatihan & Evaluasi Model Machine Learning Fatigue (SAFEWORK - Tahap 9)
Membangun dataset industri terstruktur (data_source = SYNTHETIC_DATASET),
melatih RandomForestClassifier, dan mencetak metrik evaluasi lengkap.
"""

import csv
from pathlib import Path
import numpy as np
from sklearn.ensemble import RandomForestClassifier
from sklearn.metrics import accuracy_score, classification_report, confusion_matrix
from sklearn.model_selection import train_test_split

DATASET_PATH = Path(__file__).resolve().parent / "fatigue_dataset.csv"


def generate_industrial_dataset(n_samples: int = 600, seed: int = 42):
    rng = np.random.default_rng(seed)
    rows = []
    X = []
    y = []

    for i in range(n_samples):
        regime = i % 4  # 0: Resting, 1: Active Work, 2: Moderate Fatigue, 3: High Fatigue

        if regime == 0:
            # Istirahat / kerja ringan normal -> LOW
            hr_mean = rng.normal(76.0, 5.0)
            hr_delta = rng.normal(0.2, 1.2)
            acc_rms = rng.normal(9.85, 0.15)
            gyro_rms = rng.normal(0.08, 0.04)
            move_idx = rng.normal(0.25, 0.12)
            label = "LOW"
        elif regime == 1:
            # Kerja fisik aktif (HR tinggi SEBANDING dengan gerak aktif) -> LOW / MODERATE
            hr_mean = rng.normal(114.0, 6.0)
            hr_delta = rng.normal(1.2, 1.5)
            acc_rms = rng.normal(11.10, 0.55)
            gyro_rms = rng.normal(1.45, 0.30)
            move_idx = rng.normal(4.20, 0.75)
            label = "LOW" if hr_mean < 115.0 else "MODERATE"
        elif regime == 2:
            # Kelelahan sedang -> MODERATE
            hr_mean = rng.normal(116.0, 5.0)
            hr_delta = rng.normal(4.8, 1.4)
            acc_rms = rng.normal(10.05, 0.25)
            gyro_rms = rng.normal(0.45, 0.15)
            move_idx = rng.normal(1.10, 0.30)
            label = "MODERATE"
        else:
            # Kelelahan tinggi (HR tinggi menanjak + gerak tubuh melambat) -> HIGH
            hr_mean = rng.normal(134.0, 6.5)
            hr_delta = rng.normal(8.5, 2.2)
            acc_rms = rng.normal(9.86, 0.12)
            gyro_rms = rng.normal(0.14, 0.06)
            move_idx = rng.normal(0.35, 0.14)
            label = "HIGH"

        cardiac_cost = hr_mean / (1.0 + max(0.0, move_idx))
        features = [hr_mean, hr_delta, acc_rms, gyro_rms, move_idx, cardiac_cost]
        X.append(features)
        y.append(label)

        rows.append(
            {
                "data_source": "SYNTHETIC_DATASET",
                "hr_mean": round(float(hr_mean), 2),
                "hr_delta": round(float(hr_delta), 2),
                "acc_rms": round(float(acc_rms), 3),
                "gyro_rms": round(float(gyro_rms), 3),
                "movement_intensity": round(float(move_idx), 3),
                "cardiac_cost": round(float(cardiac_cost), 2),
                "fatigue_label": label,
            }
        )

    with open(DATASET_PATH, "w", newline="", encoding="utf-8") as f:
        writer = csv.DictWriter(f, fieldnames=list(rows[0].keys()))
        writer.writeheader()
        writer.writerows(rows)

    return np.array(X), np.array(y)


def main():
    print("============================================================")
    print("SAFEWORK - Pelatihan & Evaluasi Model ML Fatigue (Tahap 9)")
    print("============================================================")

    X, y = generate_industrial_dataset(n_samples=600)
    print(f"[DATA] Dataset tersimpan ke: {DATASET_PATH} ({len(y)} sampel)")

    X_train, X_test, y_train, y_test = train_test_split(
        X, y, test_size=0.25, random_state=42, stratify=y
    )

    clf = RandomForestClassifier(
        n_estimators=15,
        max_depth=4,
        random_state=42,
    )
    clf.fit(X_train, y_train)

    y_pred = clf.predict(X_test)
    acc = accuracy_score(y_test, y_pred)

    print(f"\n[EVAL] Akurasi Uji (Test Accuracy) : {acc * 100:.2f}%\n")
    print("[EVAL] Classification Report:")
    print(classification_report(y_test, y_pred, digits=3))

    labels = ["LOW", "MODERATE", "HIGH"]
    cm = confusion_matrix(y_test, y_pred, labels=labels)
    print("[EVAL] Confusion Matrix (Baris=Aktual, Kolom=Prediksi [LOW, MODERATE, HIGH]):")
    print(cm)

    # Uji inferensi pada 3 skenario khas SAFEWORK
    scenarios = [
        ("Normal Resting", [78.0, 0.1, 9.82, 0.05, 0.20, 78.0 / 1.20]),
        ("High Activity Work", [118.0, 0.8, 11.20, 1.50, 4.50, 118.0 / 5.50]),
        ("Critical Fatigue", [135.0, 9.2, 9.84, 0.12, 0.32, 135.0 / 1.32]),
    ]
    print("\n[TEST] Verifikasi Skenario Industri:")
    for name, vec in scenarios:
        pred = clf.predict([vec])[0]
        probs = clf.predict_proba([vec])[0]
        print(f" - {name:<20} -> Prediksi: {pred:<8} | Probabilitas={np.round(probs, 2)}")


if __name__ == "__main__":
    main()