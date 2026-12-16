#pragma once
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

// Rack-free scale data and quantization maths for Quant8
// (design §§7-8). Degrees are cents including implicit unison 0,
// ascending; for repeating scales the final degree is the period.

struct ScaleData {
	std::string name;
	std::vector<float> degrees; // includes 0, ascending
	float period = 1200.f;
	bool loaded = false;
};

static inline float centsOfRatio(float num, float den) {
	return 1200.f * std::log2(num / den);
}

static inline void buildFactoryScale(int idx, ScaleData& out) {
	out = ScaleData();
	out.loaded = false;
	auto deg = [&](std::initializer_list<float> cents) {
		out.degrees.clear();
		out.degrees.push_back(0.f);
		for (float c : cents)
			out.degrees.push_back(c);
		out.period = out.degrees.back();
	};
	auto degRatio = [&](std::initializer_list<float> ratios) {
		out.degrees.clear();
		out.degrees.push_back(0.f);
		for (float r : ratios)
			out.degrees.push_back(centsOfRatio(r, 1.f));
		out.period = out.degrees.back();
	};
	auto edo = [&](int n) {
		out.degrees.clear();
		out.degrees.push_back(0.f);
		for (int i = 1; i <= n; i++)
			out.degrees.push_back(1200.f * (float)i / (float)n);
		out.period = 1200.f;
	};
	switch (idx) {
		case 0: out.name = "Chromatic"; edo(12); break;
		case 1: out.name = "Major"; deg({200.f, 400.f, 500.f, 700.f, 900.f, 1100.f, 1200.f}); break;
		case 2: out.name = "Natural Minor"; deg({200.f, 300.f, 500.f, 700.f, 800.f, 1000.f, 1200.f}); break;
		case 3: out.name = "Harmonic Minor"; deg({200.f, 300.f, 500.f, 700.f, 800.f, 1100.f, 1200.f}); break;
		case 4: out.name = "Melodic Minor"; deg({200.f, 300.f, 500.f, 700.f, 900.f, 1100.f, 1200.f}); break;
		case 5: out.name = "Dorian"; deg({200.f, 300.f, 500.f, 700.f, 900.f, 1000.f, 1200.f}); break;
		case 6: out.name = "Mixolydian"; deg({200.f, 400.f, 500.f, 700.f, 900.f, 1000.f, 1200.f}); break;
		case 7: out.name = "Major Pentatonic"; deg({200.f, 400.f, 700.f, 900.f, 1200.f}); break;
		case 8: out.name = "Minor Pentatonic"; deg({300.f, 500.f, 700.f, 1000.f, 1200.f}); break;
		case 9: out.name = "Whole Tone"; deg({200.f, 400.f, 600.f, 800.f, 1000.f, 1200.f}); break;
		case 10: out.name = "Blues"; deg({300.f, 500.f, 600.f, 700.f, 1000.f, 1200.f}); break;
		case 11: out.name = "Just Major"; degRatio({9.f / 8.f, 5.f / 4.f, 4.f / 3.f, 3.f / 2.f, 5.f / 3.f, 15.f / 8.f, 2.f}); break;
		case 12: out.name = "Pythagorean"; degRatio({9.f / 8.f, 81.f / 64.f, 4.f / 3.f, 3.f / 2.f, 27.f / 16.f, 243.f / 128.f, 2.f}); break;
		case 13: out.name = "Quarter-Comma Meantone"; deg({76.049f, 193.157f, 310.265f, 386.314f, 503.422f, 579.471f, 696.578f, 772.627f, 889.735f, 1006.843f, 1082.892f, 1200.f}); break;
		case 14: out.name = "Hijaz"; deg({100.f, 400.f, 500.f, 700.f, 800.f, 1000.f, 1200.f}); break;
		case 15: out.name = "Rast"; deg({200.f, 350.f, 500.f, 700.f, 900.f, 1050.f, 1200.f}); break;
		case 16: out.name = "Bayati"; deg({150.f, 350.f, 500.f, 700.f, 900.f, 1050.f, 1200.f}); break;
		case 17: out.name = "Persian"; deg({100.f, 400.f, 500.f, 700.f, 800.f, 1100.f, 1200.f}); break;
		case 18: out.name = "Hirajoshi"; deg({200.f, 300.f, 700.f, 800.f, 1200.f}); break;
		case 19: out.name = "Insen"; deg({100.f, 500.f, 700.f, 800.f, 1200.f}); break;
		case 20: out.name = "Pelog"; deg({165.f, 270.f, 520.f, 670.f, 950.f, 1150.f, 1200.f}); break;
		case 21: out.name = "Slendro"; deg({240.f, 480.f, 720.f, 960.f, 1200.f}); break;
		case 22: out.name = "19-EDO"; edo(19); break;
		case 23: out.name = "24-EDO"; edo(24); break;
		case 24: out.name = "31-EDO"; edo(31); break;
		case 25: {
			out.name = "Bohlen-Pierce";
			out.degrees.clear();
			out.degrees.push_back(0.f);
			for (int i = 1; i <= 13; i++)
				out.degrees.push_back(1902.f * (float)i / 13.f);
			out.period = 1902.f;
			break;
		}
		case 26: {
			out.name = "Colundi";
			// Tubbutec Colundi list (owner-supplied Colundi.scl values,
			// cents from the 10.8 Hz base; implicit degree 0 prepended).
			const float vals[37] = {
				1933.72165f, 1975.19032f, 2818.08037f, 3043.26348f, 3053.18462f, 3235.58833f,
				3322.40934f, 3530.49603f, 3825.15240f, 3937.54333f, 4018.08037f, 4520.05553f,
				4530.03723f, 4792.57023f, 5141.00234f, 5227.73258f, 5533.72165f, 5714.15694f,
				5981.87173f, 6235.67666f, 6270.30249f, 6287.35912f, 6295.82483f, 6308.44628f,
				6320.97637f, 6325.13300f, 6340.92007f, 6418.08037f, 6449.27462f, 6733.72165f,
				7039.49833f, 7064.05526f, 7184.40092f, 7562.10026f, 7618.08037f, 7927.15150f,
				12141.34485f
			};
			out.degrees.clear();
			out.degrees.push_back(0.f);
			for (float v : vals)
				out.degrees.push_back(v);
			out.period = vals[36];
			break;
		}
		default:
			out.name = "Chromatic";
			edo(12);
			break;
	}
}

// Direction: 0 Nearest, 1 Up, 2 Down.
static inline float quantizeRepeatingCents(float inputCents, const ScaleData& sc, int direction) {
	float period = sc.period;
	if (!(period > 0.f))
		period = 1200.f;
	float rel = std::fmod(inputCents, period);
	if (rel < 0.f)
		rel += period;
	float base = inputCents - rel;
	// Degrees strictly below the period (endpoint duplicates degree 0).
	// Allocation-free scan: degrees are ascending.
	float firstDeg = 0.f;
	float lastDeg = 0.f;
	bool anyDeg = false;
	for (float d : sc.degrees) {
		if (d < period - 1e-4f) {
			if (!anyDeg)
				firstDeg = d;
			lastDeg = d;
			anyDeg = true;
		}
	}
	if (!anyDeg) {
		firstDeg = 0.f;
		lastDeg = 0.f;
	}
	float chosen;
	if (direction == 1) { // Up
		chosen = period;
		for (float d : sc.degrees) {
			if (d >= period - 1e-4f)
				continue;
			if (d >= rel - 1e-6f) { chosen = d; break; }
		}
		if (chosen >= period) {
			base += period;
			chosen = 0.f;
		}
	} else if (direction == 2) { // Down
		chosen = lastDeg;
		bool found = false;
		for (float d : sc.degrees) {
			if (d >= period - 1e-4f)
				continue;
			if (d <= rel + 1e-6f) {
				chosen = d;
				found = true;
			}
		}
		if (!found) {
			base -= period;
			chosen = lastDeg;
		}
	} else { // Nearest (ties choose the higher candidate)
		float bestDist = 1e30f;
		chosen = firstDeg;
		for (int periodShift = -1; periodShift <= 1; periodShift++) {
			for (float d : sc.degrees) {
				if (d >= period - 1e-4f)
					continue;
				float cand = d + (float)periodShift * period;
				float dist = std::fabs(rel - cand);
				if (dist < bestDist - 1e-9f || (dist <= bestDist + 1e-9f && cand > chosen)) {
					bestDist = dist;
					chosen = cand;
				}
			}
		}
		return base + chosen;
	}
	return base + chosen;
}

static inline float quantizeAbsoluteCents(float inputCentsFromRef, const ScaleData& sc, int refIdx, int direction) {
	if (sc.degrees.empty())
		return inputCentsFromRef;
	refIdx = refIdx < 0 ? 0 : (refIdx >= (int)sc.degrees.size() ? (int)sc.degrees.size() - 1 : refIdx);
	float target = inputCentsFromRef + sc.degrees[(size_t)refIdx];
	float chosen;
	if (direction == 1) {
		chosen = sc.degrees.back();
		for (float d : sc.degrees) {
			if (d >= target - 1e-6f) { chosen = d; break; }
		}
	} else if (direction == 2) {
		chosen = sc.degrees.front();
		for (float d : sc.degrees) {
			if (d <= target + 1e-6f)
				chosen = d;
		}
	} else {
		chosen = sc.degrees[0];
		float bestDist = 1e30f;
		for (float d : sc.degrees) {
			float dist = std::fabs(target - d);
			if (dist < bestDist - 1e-9f || (dist <= bestDist + 1e-9f && d > chosen)) {
				bestDist = dist;
				chosen = d;
			}
		}
	}
	return chosen - sc.degrees[(size_t)refIdx];
}
