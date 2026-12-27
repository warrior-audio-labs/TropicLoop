#include "plugin.hpp"
#include "ScaleData.hpp"
#include "ScalaParser.hpp"
#include <history.hpp>
#include <osdialog.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <random>
#include <string>
#include <vector>

// Tropic Loop (Warrior Audio Labs): note-event recorder/looper/transformer.
// Spec: TropicLoop_Design_Spec.md (owner co-designed 2026-12-12).
// NOT an audio module: pitch/gate/MIDI notes and CCs only.
// Param/input/output enum order = panel creation (tab) order.

static float utSan(float v) { return std::isfinite(v) ? v : 0.f; }
static int utClampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
static float utClampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static float utClamp01(float v) { return utClampf(utSan(v), 0.f, 1.f); }
static float parseFirstFloat(const std::string& s, bool* ok) {
	const char* c = s.c_str();
	while (*c && !((*c >= '0' && *c <= '9') || *c == '-' || *c == '+')) c++;
	if (!*c) { if (ok) *ok = false; return 0.f; }
	char* end = nullptr;
	float v = std::strtof(c, &end);
	if (ok) *ok = end != c && std::isfinite(v);
	return v;
}
static int pingpongIndex(long k, int n) {
	if (n <= 1) return 0;
	long period = 2L * n - 2;
	long p = ((k % period) + period) % period;
	return (int) (p < n ? p : period - p);
}
static int sideIndex(long k, int n) {
	if (n <= 1) return 0;
	long kk = ((k % n) + n) % n;
	long pp = kk / 2;
	return (kk % 2 == 0) ? (int) pp : n - 1 - (int) pp;
}

static const char* kScaleNames[28] = {"Chromatic", "Major", "Natural Minor", "Harmonic Minor", "Melodic Minor", "Dorian", "Mixolydian", "Major Pentatonic", "Minor Pentatonic", "Whole Tone", "Blues", "Just Major", "Pythagorean", "Quarter-Comma Meantone", "Hijaz", "Rast", "Bayati", "Persian", "Hirajoshi", "Insen", "Pelog", "Slendro", "19-EDO", "24-EDO", "31-EDO", "Bohlen-Pierce", "Colundi", "Custom Scala"};

struct TropicLoop : Module {
	enum ParamId {
		MODE_PARAM, RUN_PARAM, CAPTURE_PARAM, OVERDUB_PARAM, RESET_BUTTON_PARAM,
		TEMPO_PARAM, LENGTH_PARAM, GATE_LENGTH_PARAM,
		TF_PARAM, TF_AMOUNT_PARAM, TF_AUTO_APPLY_PARAM, TF_APPLY_PARAM, TF_SEC1_PARAM, TF_SEC2_PARAM, TF_SEC3_PARAM,
		LIVE_DRYWET_PARAM, LIVE_QUANTIZE_PARAM, LIVE_SCALE_PARAM, LIVE_ARPEGGIATE_PARAM,
		LIVE_TRANSPOSE_PARAM, LIVE_TRANSPOSE_UNIT_PARAM, LIVE_TRANSPOSE_UP_PARAM, LIVE_TRANSPOSE_DOWN_PARAM, LIVE_PROBABILITY_PARAM,
		CC_A_SELECT_PARAM, CC_A_ATTEN_PARAM, CC_B_SELECT_PARAM, CC_B_ATTEN_PARAM,
		PARAMS_LEN
	};
	enum InputId {
		IN_CLOCK, IN_RUN, IN_RESET, IN_GATE, IN_PITCH, IN_CAPTURE_TRIG, IN_TF_TRIGGER, IN_TEMPO_CV,
		INPUTS_LEN
	};
	enum OutputId { OUT_PITCH, OUT_GATE, OUT_VELOCITY, OUT_CC_A, OUT_CC_B, OUT_EOC, OUT_CLOCK, OUTPUTS_LEN };
	enum LightId { STEP_LIGHT, LIGHTS_LEN };
	enum Mode { MODE_LIVE = 0, MODE_CAPTURE = 1, MODE_LOOP = 2 };

	static constexpr int MAX_STEPS = 128;
	static constexpr int MAX_NOTES = 4;

	struct CapStep {
		int notes[MAX_NOTES] = {60, 60, 60, 60};
		float vels[MAX_NOTES] = {0.f, 0.f, 0.f, 0.f};
		int noteCount = 0;
		float gateLengthOverride = -1.f;
		float warpOffset = 0.f;
		uint8_t chopParts = 0;
		uint8_t chopGapMask = 0;
		float chopVariation = 0.f;
		float glideTime = 0.f;
		uint8_t arpCount = 0;
		int arpPitches[4] = {0, 0, 0, 0};
	};
	struct CcLane {
		uint8_t n = 0;
		uint8_t cc[16] = {};
		uint8_t val[16] = {};
	};
	struct LiveNote { int midi; float vel; };

	std::array<CapStep, MAX_STEPS> buffer{};
	std::array<CcLane, MAX_STEPS> lanes{};
	std::array<CapStep, MAX_STEPS> undoBuffer{};
	std::array<CcLane, MAX_STEPS> undoLanes{};
	bool hasUndo = false;
	int recordedSteps = 0;

	ScaleData customScale;

	// ---- quantities ----
	struct TempoQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			auto* m = dynamic_cast<TropicLoop*>(module);
			float bpm = m ? m->effTempoBpm() : getValue();
			return string::f("%.0f BPM", (double) std::round(bpm));
		}
		void setDisplayValueString(std::string s) override {
			bool ok = false;
			float v = parseFirstFloat(s, &ok);
			if (ok) setValue(utClampf(v, 30.f, 300.f));
		}
	};
	struct LengthQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			return string::f("%d bars", utClampi((int) std::round(getValue()), 1, 8));
		}
		void setDisplayValueString(std::string s) override {
			bool ok = false;
			float v = parseFirstFloat(s, &ok);
			if (ok) setValue((float) utClampi((int) std::round(v), 1, 8));
		}
	};
	struct ScaleQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			int idx = utClampi((int) std::round(getValue()), 0, 27);
			auto* m = dynamic_cast<TropicLoop*>(module);
			if (idx == 27 && m && m->customScale.loaded && !m->customScale.name.empty())
				return m->customScale.name;
			return kScaleNames[idx];
		}
		void setDisplayValueString(std::string s) override {
			std::string low = s;
			for (char& c : low) if (c >= 'A' && c <= 'Z') c = (char) (c + 32);
			for (int i = 0; i < 28; i++) {
				std::string n = kScaleNames[i];
				for (char& c : n) if (c >= 'A' && c <= 'Z') c = (char) (c + 32);
				if (low == n) { setValue((float) i); return; }
			}
			bool ok = false;
			float v = parseFirstFloat(s, &ok);
			if (ok) setValue((float) utClampi((int) std::round(v) - 1, 0, 27));
		}
	};
	struct TransposeQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			auto* m = dynamic_cast<TropicLoop*>(module);
			int semi = (int) std::round(getValue());
			if (m && m->params[LIVE_TRANSPOSE_UNIT_PARAM].getValue() > 0.5f)
				return string::f("%+d octaves", (int) std::round(semi / 12.f));
			return string::f("%+d semitones", semi);
		}
		void setDisplayValueString(std::string s) override {
			bool ok = false;
			float v = parseFirstFloat(s, &ok);
			if (!ok) return;
			auto* m = dynamic_cast<TropicLoop*>(module);
			bool octMode = m && m->params[LIVE_TRANSPOSE_UNIT_PARAM].getValue() > 0.5f;
			setValue(utClampf(octMode ? v * 12.f : v, -24.f, 24.f));
		}
	};
	struct CcSelectQuantity : ParamQuantity {
		std::string getDisplayValueString() override {
			return string::f("CC %d", utClampi((int) std::round(getValue()), 0, 127));
		}
		void setDisplayValueString(std::string s) override {
			bool ok = false;
			float v = parseFirstFloat(s, &ok);
			if (ok) setValue((float) utClampi((int) std::round(v), 0, 127));
		}
	};

	// ---- transform system (adapted from the suite DSQ/MSQ engine) ----
	enum TfKind { TF_RECOMBINE = 0, TF_CHOP, TF_CONNECT, TF_SPAN, TF_WARP, TF_QUANTIZE, TF_GLISSANDO, TF_ARPEGGIO, TF_KIND_LEN };
	struct TfSettings { float sec[3] = {0.f, 0.f, 0.f}; };
	std::array<TfSettings, TF_KIND_LEN> tfSettings{};
	int lastTransform = -1;

	struct FocusedQuantity : ParamQuantity {
		int slot = 0;
		std::string getDisplayValueString() override {
			auto* m = dynamic_cast<TropicLoop*>(module);
			if (!m) return "0";
			return m->focusedDisplay(slot, getValue());
		}
		void setDisplayValueString(std::string s) override {
			bool ok = false;
			float v = parseFirstFloat(s, &ok);
			if (ok) setValue(utClampf(v, 0.f, 15.f));
		}
	};

	TropicLoop() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configSwitch(MODE_PARAM, 0.f, 2.f, 0.f, "Mode", {"Live", "Capture", "Loop"});
		configSwitch(RUN_PARAM, 0.f, 1.f, 1.f, "Run", {"Stopped", "Running"});
		configButton(CAPTURE_PARAM, "Capture");
		configSwitch(OVERDUB_PARAM, 0.f, 1.f, 0.f, "Overdub", {"Off", "On"});
		configButton(RESET_BUTTON_PARAM, "Reset");
		configParam<TempoQuantity>(TEMPO_PARAM, 30.f, 300.f, 120.f, "Tempo", " BPM");
		configParam<LengthQuantity>(LENGTH_PARAM, 1.f, 8.f, 2.f, "Capture length");
		getParamQuantity(LENGTH_PARAM)->snapEnabled = true;
		configParam(GATE_LENGTH_PARAM, 0.01f, 1.f, 0.5f, "Gate length", " %", 0.f, 100.f);
		configSwitch(TF_PARAM, 0.f, 7.f, 0.f, "Transform", {"Recombine", "Chop", "Connect", "Span", "Time Warp", "Quantize", "Glissando", "Arpeggio"});
		configParam(TF_AMOUNT_PARAM, 0.f, 1.f, 1.f, "Transform Amount", " %", 0.f, 100.f);
		configSwitch(TF_AUTO_APPLY_PARAM, 0.f, 1.f, 0.f, "Transform Auto-Apply", {"Off", "On"});
		configButton(TF_APPLY_PARAM, "Apply transformation");
		configParam<FocusedQuantity>(TF_SEC1_PARAM, 0.f, 15.f, 0.f, "Transform option 1");
		configParam<FocusedQuantity>(TF_SEC2_PARAM, 0.f, 15.f, 0.f, "Transform option 2");
		configParam<FocusedQuantity>(TF_SEC3_PARAM, 0.f, 15.f, 1.f, "Transform option 3");
		for (int s = 0; s < 3; s++) {
			getParamQuantity(TF_SEC1_PARAM + s)->snapEnabled = true;
			dynamic_cast<FocusedQuantity*>(getParamQuantity(TF_SEC1_PARAM + s))->slot = s;
		}
		configParam(LIVE_DRYWET_PARAM, 0.f, 1.f, 0.f, "Live Dry/Wet", " %", 0.f, 100.f);
		configSwitch(LIVE_QUANTIZE_PARAM, 0.f, 1.f, 0.f, "Live Scale Quantize", {"Off", "On"});
		configParam<ScaleQuantity>(LIVE_SCALE_PARAM, 0.f, 27.f, 2.f, "Live scale");
		getParamQuantity(LIVE_SCALE_PARAM)->snapEnabled = true;
		configSwitch(LIVE_ARPEGGIATE_PARAM, 0.f, 1.f, 0.f, "Live Arpeggiate", {"Off", "On"});
		configParam<TransposeQuantity>(LIVE_TRANSPOSE_PARAM, -24.f, 24.f, 0.f, "Live Transpose");
		getParamQuantity(LIVE_TRANSPOSE_PARAM)->snapEnabled = true;
		configSwitch(LIVE_TRANSPOSE_UNIT_PARAM, 0.f, 1.f, 0.f, "Live Transpose unit", {"Semitones", "Octaves"});
		configButton(LIVE_TRANSPOSE_UP_PARAM, "Live Transpose up");
		configButton(LIVE_TRANSPOSE_DOWN_PARAM, "Live Transpose down");
		configParam(LIVE_PROBABILITY_PARAM, 0.f, 1.f, 1.f, "Live Probability", " %", 0.f, 100.f);
		configParam<CcSelectQuantity>(CC_A_SELECT_PARAM, 0.f, 127.f, 1.f, "CC Output A selector");
		getParamQuantity(CC_A_SELECT_PARAM)->snapEnabled = true;
		configParam(CC_A_ATTEN_PARAM, -1.f, 1.f, 1.f, "CC Output A attenuverter", " %", -100.f, 100.f);
		configParam<CcSelectQuantity>(CC_B_SELECT_PARAM, 0.f, 127.f, 11.f, "CC Output B selector");
		getParamQuantity(CC_B_SELECT_PARAM)->snapEnabled = true;
		configParam(CC_B_ATTEN_PARAM, -1.f, 1.f, 1.f, "CC Output B attenuverter", " %", -100.f, 100.f);

		auto setTf = [this](int k, float a, float b, float c) {
			tfSettings[(size_t) k].sec[0] = a;
			tfSettings[(size_t) k].sec[1] = b;
			tfSettings[(size_t) k].sec[2] = c;
		};
		setTf(TF_RECOMBINE, 0.f, 0.f, 1.f);
		setTf(TF_CHOP, 0.f, 0.f, 0.f);
		setTf(TF_CONNECT, 8.f, 8.f, 8.f);
		setTf(TF_SPAN, 0.f, 0.f, 0.f);
		setTf(TF_WARP, 0.f, 0.f, 0.f);
		setTf(TF_QUANTIZE, 2.f, 0.f, 0.f);
		setTf(TF_GLISSANDO, 8.f, 0.f, 0.f);
		setTf(TF_ARPEGGIO, 0.f, 0.f, 7.f);
		lastTransform = TF_RECOMBINE;

		configInput(IN_CLOCK, "Clock input");
		configInput(IN_RUN, "Run input");
		configInput(IN_RESET, "Reset input");
		configInput(IN_GATE, "Gate input");
		configInput(IN_PITCH, "Pitch input");
		configInput(IN_CAPTURE_TRIG, "Capture trigger");
		configInput(IN_TF_TRIGGER, "Transform trigger");
		configInput(IN_TEMPO_CV, "Tempo CV");
		configOutput(OUT_PITCH, "Pitch output");
		configOutput(OUT_GATE, "Gate output");
		configOutput(OUT_VELOCITY, "Velocity output");
		configOutput(OUT_CC_A, "CC Output A");
		configOutput(OUT_CC_B, "CC Output B");
		configOutput(OUT_EOC, "End of pattern output");
		configOutput(OUT_CLOCK, "Clock output");

		rng.seed((unsigned) rack::random::u32() ^ (unsigned) (uintptr_t) this ^ 0x71c0u);
	}

	// ---- helpers ----
	float paramVal(int pid) { return utSan(params[pid].getValue()); }
	int paramInt(int pid, int lo, int hi) { return utClampi((int) std::round(paramVal(pid)), lo, hi); }
	bool connected(int iid) { return inputs[iid].isConnected(); }
	float cvVolts(int iid) { return connected(iid) ? utSan(inputs[iid].getVoltage()) : 0.f; }
	float effTempoBpm() {
		float bpm = utClampf(paramVal(TEMPO_PARAM), 30.f, 300.f);
		if (connected(IN_TEMPO_CV))
			bpm += utClampf(cvVolts(IN_TEMPO_CV), 0.f, 10.f) * 15.f;
		return utClampf(bpm, 30.f, 300.f);
	}
	int lengthBars() { return paramInt(LENGTH_PARAM, 1, 8); }
	float rnd01() { return std::uniform_real_distribution<float>(0.f, 1.f)(rng); }
	bool lockedNow() { return false; } // no lock control on this module; transforms gate on Apply only

	int tfIndex() { return paramInt(TF_PARAM, 0, TF_KIND_LEN - 1); }
	float tfAmount() { return utClamp01(paramVal(TF_AMOUNT_PARAM)); }
	float secFrac(int slot) { return utClampf(paramVal(TF_SEC1_PARAM + slot) / 15.f, 0.f, 1.f); }
	int secIndex(int slot, int maxOpt) {
		return utClampi((int) std::round(paramVal(TF_SEC1_PARAM + slot)), 0, std::max(0, maxOpt - 1));
	}
	int tfSecRole(int tf, int slot) {
		switch (tf) {
			case TF_RECOMBINE: return slot == 2 ? 2 : 0;
			case TF_CHOP: return slot == 2 ? 1 : 0;
			case TF_CONNECT: return 1;
			case TF_SPAN: return slot == 0 ? 0 : 3;
			case TF_WARP: return slot == 0 ? 0 : 3;
			case TF_QUANTIZE: return slot == 0 ? 0 : 3;
			case TF_GLISSANDO: return slot == 0 ? 1 : 3;
			case TF_ARPEGGIO: return slot == 2 ? 2 : 0;
			default: return 3;
		}
	}
	std::string tfSecOption(int tf, int slot, int idx) {
		switch (tf) {
			case TF_RECOMBINE:
				if (slot == 0) { static const char* o[4] = {"Pitch", "Rhythm", "Velocity", "Gate Length"}; return o[utClampi(idx, 0, 3)]; }
				{ static const char* o[3] = {"Shuffle", "Mirror", "Rotate"}; return o[utClampi(idx, 0, 2)]; }
			case TF_CHOP:
				if (slot == 0) return std::to_string(idx + 2) + " per note";
				{ static const char* o[3] = {"No gaps", "Drop every 2nd", "Drop every 3rd"}; return o[utClampi(idx, 0, 2)]; }
			case TF_SPAN: { static const char* o[3] = {"Legato", "Tenuto", "Staccato"}; return o[utClampi(idx, 0, 2)]; }
			case TF_WARP: { static const char* o[4] = {"Accelerando", "Ritardando", "S-Curve", "U-Curve"}; return o[utClampi(idx, 0, 3)]; }
			case TF_QUANTIZE: { static const char* o[4] = {"Quarter", "Eighth", "Sixteenth", "Sixteenth Triplet"}; return o[utClampi(idx, 0, 3)]; }
			case TF_ARPEGGIO:
				if (slot == 0) { static const char* o[8] = {"Up", "Down", "Up-Down", "Down-Up", "Random", "Forward", "Backward", "Side to Side"}; return o[utClampi(idx, 0, 7)]; }
				return std::to_string(idx + 2) + " per note";
			default: return "";
		}
	}
	int tfSecOptionCount(int tf, int slot) {
		switch (tf) {
			case TF_RECOMBINE: return slot == 0 ? 4 : 3;
			case TF_CHOP: return 3;
			case TF_SPAN: return 3;
			case TF_WARP: return 4;
			case TF_QUANTIZE: return 4;
			case TF_ARPEGGIO: return slot == 0 ? 8 : 3;
			default: return 0;
		}
	}
	std::string focusedDisplay(int slot, float v) {
		int tf = tfIndex();
		int role = tfSecRole(tf, slot);
		if (role == 3) return "Not used";
		if (role == 1) return string::f("%d%%", (int) std::round(utClampf(v / 15.f, 0.f, 1.f) * 100.f));
		if (role == 2) return string::f("%d", utClampi((int) std::round(v), 0, 15));
		int idx = utClampi((int) std::round(v), 0, std::max(0, tfSecOptionCount(tf, slot) - 1));
		return tfSecOption(tf, slot, idx);
	}
	void tfSyncSecondaries() {
		int tf = tfIndex();
		if (tf == lastTransform) return;
		if (lastTransform >= 0 && lastTransform < TF_KIND_LEN) {
			for (int s = 0; s < 3; s++)
				tfSettings[(size_t) lastTransform].sec[s] = paramVal(TF_SEC1_PARAM + s);
		}
		for (int s = 0; s < 3; s++)
			params[TF_SEC1_PARAM + s].setValue(tfSettings[(size_t) tf].sec[s]);
		lastTransform = tf;
	}
	void saveUndo() {
		undoBuffer = buffer;
		undoLanes = lanes;
		hasUndo = true;
	}
	void undoLast() {
		if (!hasUndo) return;
		buffer = undoBuffer;
		lanes = undoLanes;
		hasUndo = false;
		subActive = false;
		glideTimer = 0;
	}

	template <typename T>
	void tfPermute(std::vector<T>& vals, int mode, int rotSteps, float amount) {
		int n = (int) vals.size();
		if (n <= 1) return;
		std::vector<int> part;
		for (int i = 0; i < n; i++) if (rnd01() < amount) part.push_back(i);
		if ((int) part.size() <= 1) return;
		std::vector<T> sub;
		for (int i : part) sub.push_back(vals[(size_t) i]);
		if (mode == 0) {
			for (int i = (int) sub.size() - 1; i > 0; i--) {
				std::uniform_int_distribution<int> d(0, i);
				std::swap(sub[(size_t) i], sub[(size_t) d(rng)]);
			}
		} else if (mode == 1) {
			std::reverse(sub.begin(), sub.end());
		} else {
			int r = ((rotSteps % (int) sub.size()) + (int) sub.size()) % (int) sub.size();
			std::rotate(sub.begin(), sub.begin() + r, sub.end());
		}
		for (size_t k = 0; k < part.size(); k++) vals[(size_t) part[k]] = sub[k];
	}

	int playSteps() {
		int want = lengthBars() * 16;
		if (recordedSteps > 0) want = std::min(want, recordedSteps);
		return utClampi(want, 1, MAX_STEPS);
	}

	// Scale-degree sequence in cents for the live scale (Quant8 engine copy).
	ScaleData effectiveScaleData() {
		int idx = paramInt(LIVE_SCALE_PARAM, 0, 27);
		if (idx == 27 && customScale.loaded) return customScale;
		ScaleData sc;
		buildFactoryScale(idx > 26 ? 0 : idx, sc);
		sc.loaded = true;
		return sc;
	}
	int quantizeMidiToScale(int midi) {
		ScaleData sc = effectiveScaleData();
		float centsIn = (float) midi * 100.f;
		float q = quantizeRepeatingCents(centsIn, sc, 0);
		return utClampi((int) std::round(q / 100.f), 0, 127);
	}
	int scaleDegreeCents(const ScaleData& sc, int k) const {
		std::vector<float> inner;
		float period = sc.period > 0.f ? sc.period : 1200.f;
		for (float d : sc.degrees) if (d < period - 0.01f) inner.push_back(d);
		if (inner.empty()) inner.push_back(0.f);
		int dc = (int) inner.size();
		int oct = k >= 0 ? k / dc : -((-k + dc - 1) / dc);
		int idx = ((k % dc) + dc) % dc;
		return (int) std::round(oct * period + inner[(size_t) idx]);
	}
	int arpWalkIndex(int shape, long j, int window) {
		if (window <= 1) return 0;
		switch (shape) {
			case 1: case 6: return window - 1 - (int) (j % window);
			case 2: return pingpongIndex(j, window);
			case 3: return window - 1 - pingpongIndex(j, window);
			case 4: { std::uniform_int_distribution<int> d(0, window - 1); return d(rng); }
			case 7: return sideIndex(j, window);
			default: return (int) (j % window);
		}
	}

	void applyTransform() {
		saveUndo();
		int len = playSteps();
		if (recordedSteps > 0) len = std::min(len, recordedSteps);
		int tf = tfIndex();
		float amount = tfAmount();
		switch (tf) {
			case TF_RECOMBINE: {
				int dim = secIndex(0, 4);
				int mode = secIndex(1, 3);
				int rot = secIndex(2, 16);
				if (dim == 0) {
					// Pitch: permute primary notes among steps that have notes.
					std::vector<int> idxs;
					std::vector<int> vals;
					for (int i = 0; i < len; i++) if (buffer[i].noteCount > 0) { idxs.push_back(i); vals.push_back(buffer[i].notes[0]); }
					tfPermute(vals, mode, rot, amount);
					for (size_t k = 0; k < idxs.size(); k++) buffer[idxs[k]].notes[0] = vals[k];
				} else if (dim == 1) {
					// Rhythm: permute (noteCount + CC lane) units among steps.
					struct RhythmUnit { int count; CcLane lane; };
					std::vector<RhythmUnit> vals((size_t) len);
					for (int i = 0; i < len; i++) vals[(size_t) i] = {buffer[i].noteCount, lanes[i]};
					tfPermute(vals, mode, rot, amount);
					for (int i = 0; i < len; i++) {
						int newCount = utClampi(vals[(size_t) i].count, 0, MAX_NOTES);
						// Keep existing pitch data up to the new count; extra slots keep old notes.
						buffer[i].noteCount = newCount;
						lanes[i] = vals[(size_t) i].lane;
					}
				} else if (dim == 2) {
					std::vector<int> idxs;
					std::vector<float> vals;
					for (int i = 0; i < len; i++) if (buffer[i].noteCount > 0) { idxs.push_back(i); vals.push_back(buffer[i].vels[0]); }
					tfPermute(vals, mode, rot, amount);
					for (size_t k = 0; k < idxs.size(); k++) buffer[idxs[k]].vels[0] = utClampf(vals[k], 0.f, 1.f);
				} else {
					std::vector<float> vals((size_t) len);
					for (int i = 0; i < len; i++) vals[(size_t) i] = buffer[i].gateLengthOverride;
					tfPermute(vals, mode, rot, amount);
					for (int i = 0; i < len; i++) buffer[i].gateLengthOverride = vals[(size_t) i];
				}
				break;
			}
			case TF_CHOP: {
				int parts = 2 + secIndex(0, 3);
				int gapMode = secIndex(1, 3);
				float variation = secFrac(2);
				uint8_t mask = gapMode == 1 ? (uint8_t) 0xAA : (gapMode == 2 ? (uint8_t) 0x24 : (uint8_t) 0);
				for (int i = 0; i < len; i++) {
					CapStep& s = buffer[i];
					if (s.noteCount <= 0) continue;
					if (rnd01() >= amount) continue;
					s.chopParts = (uint8_t) parts;
					s.chopGapMask = mask;
					s.chopVariation = variation;
				}
				break;
			}
			case TF_CONNECT: {
				float density = secFrac(0);
				float spreadSemis = secFrac(1) * 7.f;
				float tieChance = secFrac(2);
				for (int seg = 0; seg < len;) {
					int a = seg;
					while (a < len && buffer[a].noteCount <= 0) a++;
					if (a >= len) break;
					int b = a + 1;
					while (b < len && buffer[b].noteCount <= 0) b++;
					if (b >= len) break;
					for (int i = a + 1; i < b; i++) {
						CapStep& s = buffer[i];
						if (s.noteCount > 0) continue;
						if (rnd01() >= density * amount) continue;
						float tt = (float) (i - a) / (float) (b - a);
						int na = buffer[a].notes[0];
						int nb = buffer[b].notes[0];
						int midi = (int) std::round(na + (float) (nb - na) * tt + (rnd01() - 0.5f) * 2.f * spreadSemis);
						s.notes[0] = utClampi(midi, 0, 127);
						s.vels[0] = utClampf(buffer[a].vels[0] + (buffer[b].vels[0] - buffer[a].vels[0]) * tt, 0.05f, 1.f);
						s.noteCount = 1;
						if (rnd01() < tieChance) s.gateLengthOverride = 1.f;
					}
					seg = b;
				}
				break;
			}
			case TF_SPAN: {
				int artic = secIndex(0, 3);
				float target = artic == 0 ? 1.f : (artic == 1 ? 0.85f : 0.2f);
				float globalGL = utClamp01(paramVal(GATE_LENGTH_PARAM));
				for (int i = 0; i < len; i++) {
					CapStep& s = buffer[i];
					float cur = s.gateLengthOverride >= 0.f ? s.gateLengthOverride : globalGL;
					s.gateLengthOverride = utClampf(cur + (target - cur) * amount, 0.02f, 1.f);
				}
				break;
			}
			case TF_WARP: {
				int curve = secIndex(0, 4);
				const float pi = 3.14159265f;
				for (int i = 0; i < len; i++) {
					float tt = (float) (i % 16) / 15.f;
					float c = 0.f;
					switch (curve) {
						case 0: c = 1.f - tt; break;
						case 1: c = tt; break;
						case 2: c = std::sin(tt * pi); break;
						default: c = 1.f - std::sin(tt * pi); break;
					}
					buffer[i].warpOffset = utClampf(c * 0.45f * amount, 0.f, 0.5f);
				}
				break;
			}
			case TF_QUANTIZE: {
				float keep = 1.f - amount;
				for (int i = 0; i < len; i++) {
					buffer[i].warpOffset *= keep;
					buffer[i].chopVariation *= keep;
					if (amount >= 0.999f && (i % 16) % 4 == 0) buffer[i].warpOffset = 0.f;
				}
				break;
			}
			case TF_GLISSANDO: {
				float glide = secFrac(0) * amount;
				for (int i = 0; i < len; i++) buffer[i].glideTime = glide;
				break;
			}
			case TF_ARPEGGIO: {
				int shape = secIndex(0, 8);
				int perNote = 2 + secIndex(1, 3);
				int rangeDeg = secIndex(2, 16);
				int window = rangeDeg + 1;
				ScaleData sc = effectiveScaleData();
				for (int i = 0; i < len; i++) {
					CapStep& s = buffer[i];
					if (s.noteCount <= 0) continue;
					if (rnd01() >= amount) continue;
					int baseNote = s.notes[0];
					int baseIdx = 0;
					int best = 999999;
					for (int k = -60; k <= 140; k++) {
						int cand = (int) std::round(scaleDegreeCents(sc, k) / 100.f);
						int dist = std::abs(cand - baseNote);
						if (dist < best) { best = dist; baseIdx = k; }
					}
					s.arpCount = (uint8_t) perNote;
					for (int j = 0; j < perNote && j < 4; j++) {
						int wi = arpWalkIndex(shape, j, window);
						s.arpPitches[j] = utClampi((int) std::round(scaleDegreeCents(sc, baseIdx + wi) / 100.f), 0, 127);
					}
				}
				break;
			}
			default: break;
		}
	}

	// ---- transport / capture state ----
	std::mt19937 rng;
	double phase = 0.0;
	int playPos = 0;
	int capPos = 0;
	bool captureActive = false;
	int lastModeParam = 0;
	int pendingStepTrigger = 0;
	bool prevRunning = false;
	float lastStepSeconds = 0.125f;
	double samplesSinceLastStep = 0.0;
	int swingStepCount = 0;
	int gateSamplesRemaining = 0;
	float lastPitchVolts = 0.f;
	bool subActive = false;
	bool subIsArp = false;
	int subIdx = 0;
	int subTotal = 0;
	int subTimer = 0;
	int subDurSamples = 0;
	int subPitches[4] = {0, 0, 0, 0};
	int subBaseNotes[MAX_NOTES] = {60, 60, 60, 60};
	int subBaseCount = 0;
	uint8_t subChopMask = 0;
	float subChopVar = 0.f;
	float subGateLen = 0.5f;
	int subMidi = 60;
	float glideFromV = 0.f;
	float glideToV = 0.f;
	int glideTimer = 0;
	int glideDurSamples = 0;
	float stepLightB = 0.f;
	std::vector<LiveNote> lastLiveOut;

	midi::InputQueue midiInput;
	midi::Output midiOutput;
	int midiInChannel = 0;  // 0 omni
	int midiOutChannel = 0; // stored 0-based
	struct HeldNote { int midi; float vel; };
	std::vector<HeldNote> heldMidi;
	float lastCcLive[128] = {};
	bool ccDirty[128] = {};
	bool midiActiveNotes[128] = {};
	float midiActiveVel[128] = {};

	dsp::SchmittTrigger clockTrig, resetTrig, resetBtnTrig, captureBtnTrig, captureTrigIn, tfApplyTrig, tfTrigIn, transUpTrig, transDownTrig;
	dsp::PulseGenerator eocPulse, clockPulse;

	int modeParam() { return paramInt(MODE_PARAM, 0, 2); }
	int effectiveMode() { return captureActive ? MODE_CAPTURE : modeParam(); }

	void collectLiveRawNotes(std::vector<LiveNote>& out) {
		out.clear();
		if (connected(IN_PITCH)) {
			int ch = inputs[IN_PITCH].getChannels();
			std::vector<float> volts;
			for (int c = 0; c < ch; c++) {
				float v = utSan(inputs[IN_PITCH].getVoltage(c));
				if (std::isfinite(v)) volts.push_back(v);
			}
			std::sort(volts.begin(), volts.end());
			for (float v : volts) {
				if ((int) out.size() >= MAX_NOTES) break;
				out.push_back({utClampi((int) std::round(v * 12.f + 60.f), 0, 127), 0.8f});
			}
			return;
		}
		for (auto& h : heldMidi) {
			if ((int) out.size() >= MAX_NOTES) break;
			out.push_back({h.midi, h.vel});
		}
		std::sort(out.begin(), out.end(), [](const LiveNote& a, const LiveNote& b) { return a.midi < b.midi; });
	}

	std::vector<LiveNote> processLiveNotes(const std::vector<LiveNote>& in) {
		std::vector<LiveNote> out;
		float wetChance = utClamp01(paramVal(LIVE_DRYWET_PARAM));
		bool quantizeOn = paramVal(LIVE_QUANTIZE_PARAM) > 0.5f;
		int transposeSemi = (int) std::round(paramVal(LIVE_TRANSPOSE_PARAM));
		if (paramVal(LIVE_TRANSPOSE_UNIT_PARAM) > 0.5f) transposeSemi *= 12;
		float prob = utClamp01(paramVal(LIVE_PROBABILITY_PARAM));
		for (auto n : in) {
			bool wet = rnd01() < wetChance;
			if (!wet) { out.push_back(n); continue; }
			if (rnd01() >= prob) continue;
			int midi = n.midi;
			if (quantizeOn) midi = quantizeMidiToScale(midi);
			midi = utClampi(midi + transposeSemi, 0, 127);
			out.push_back({midi, n.vel});
		}
		std::sort(out.begin(), out.end(), [](const LiveNote& a, const LiveNote& b) { return a.midi < b.midi; });
		return out;
	}

	void snapshotIntoStep(CapStep& st, CcLane& lane, const std::vector<LiveNote>& notes) {
		st = CapStep();
		st.noteCount = utClampi((int) notes.size(), 0, MAX_NOTES);
		for (int i = 0; i < st.noteCount; i++) {
			st.notes[i] = notes[(size_t) i].midi;
			st.vels[i] = notes[(size_t) i].vel;
		}
		lane.n = 0;
		for (int cc = 0; cc < 128 && lane.n < 16; cc++) {
			if (ccDirty[cc]) {
				lane.cc[lane.n] = (uint8_t) cc;
				lane.val[lane.n] = (uint8_t) utClampi((int) std::round(lastCcLive[cc]), 0, 255);
				lane.n++;
			}
		}
	}

	void startCapture() {
		saveUndo();
		captureActive = true;
		capPos = 0;
		for (auto& b : buffer) b = CapStep();
		for (auto& l : lanes) l = CcLane();
		recordedSteps = 0;
		params[MODE_PARAM].setValue((float) MODE_CAPTURE);
		subActive = false;
		glideTimer = 0;
	}

	void emitMidiDiff(const std::vector<LiveNote>& notes, int64_t frame) {
		bool want[128] = {};
		float wantVel[128] = {};
		for (auto& n : notes) { want[n.midi] = true; wantVel[n.midi] = n.vel; }
		for (int m = 0; m < 128; m++) {
			if (midiActiveNotes[m] && !want[m]) {
				midi::Message msg;
				msg.setStatus(0x8);
				msg.setChannel((uint8_t) midiOutChannel);
				msg.setNote((uint8_t) m);
				msg.setValue(0);
				msg.frame = frame;
				midiOutput.sendMessage(msg);
				midiActiveNotes[m] = false;
			}
		}
		for (auto& n : notes) {
			if (!midiActiveNotes[n.midi]) {
				midi::Message msg;
				msg.setStatus(0x9);
				msg.setChannel((uint8_t) midiOutChannel);
				msg.setNote((uint8_t) n.midi);
				msg.setValue((uint8_t) utClampi((int) std::round(n.vel * 127.f), 1, 127));
				msg.frame = frame;
				midiOutput.sendMessage(msg);
				midiActiveNotes[n.midi] = true;
				midiActiveVel[n.midi] = n.vel;
			}
		}
		(void) wantVel;
	}
	void emitMidiCc(int cc, int val, int64_t frame) {
		midi::Message msg;
		msg.setStatus(0xb);
		msg.setChannel((uint8_t) midiOutChannel);
		msg.setNote((uint8_t) cc);
		msg.setValue((uint8_t) utClampi(val, 0, 127));
		msg.frame = frame;
		midiOutput.sendMessage(msg);
	}
	void midiAllNotesOff(int64_t frame) {
		for (int m = 0; m < 128; m++) {
			if (!midiActiveNotes[m]) continue;
			midi::Message msg;
			msg.setStatus(0x8);
			msg.setChannel((uint8_t) midiOutChannel);
			msg.setNote((uint8_t) m);
			msg.setValue(0);
			msg.frame = frame;
			midiOutput.sendMessage(msg);
			midiActiveNotes[m] = false;
		}
	}

	void processMidi(int64_t frame) {
		midi::Message msg;
		while (midiInput.tryPop(&msg, frame)) {
			int ch = (int) msg.getChannel() + 1;
			if (midiInChannel != 0 && ch != midiInChannel) continue;
			uint8_t st = msg.getStatus();
			if (st == 0x9 && msg.getValue() > 0) {
				int note = (int) msg.getNote();
				bool exists = false;
				for (auto& h : heldMidi) if (h.midi == note) { exists = true; h.vel = msg.getValue() / 127.f; }
				if (!exists) heldMidi.push_back({note, msg.getValue() / 127.f});
				std::sort(heldMidi.begin(), heldMidi.end(), [](const HeldNote& a, const HeldNote& b) { return a.midi < b.midi; });
			} else if (st == 0x8 || (st == 0x9 && msg.getValue() == 0)) {
				int note = (int) msg.getNote();
				heldMidi.erase(std::remove_if(heldMidi.begin(), heldMidi.end(), [&](const HeldNote& h) { return h.midi == note; }), heldMidi.end());
			} else if (st == 0xb) {
				int cc = (int) msg.getNote();
				lastCcLive[cc] = (float) msg.getValue();
				ccDirty[cc] = true;
			}
			// Pitch bend (0xE) intentionally ignored in v1.
		}
	}

	void setupSubsteps(const CapStep& st, float stepSeconds, const ProcessArgs& args, bool fire) {
		subActive = false;
		if (!fire) return;
		float stepDur = stepSeconds;
		int total = std::max(1, (int) std::round(stepDur * args.sampleRate));
		int subs = st.arpCount > 1 ? st.arpCount : (st.chopParts > 1 ? st.chopParts : 1);
		if (subs <= 1) return;
		subActive = true;
		subIsArp = st.arpCount > 1;
		subTotal = subs;
		subIdx = 0;
		subDurSamples = std::max(1, total / subs);
		subTimer = subDurSamples;
		subBaseCount = st.noteCount;
		for (int i = 0; i < MAX_NOTES; i++) { subBaseNotes[i] = st.notes[i]; subPitches[i] = st.arpPitches[i]; }
		subChopMask = st.chopGapMask;
		subChopVar = st.chopVariation;
		subGateLen = st.gateLengthOverride >= 0.f ? utClampf(st.gateLengthOverride, 0.02f, 1.f) : utClamp01(paramVal(GATE_LENGTH_PARAM));
		subMidi = subIsArp ? st.arpPitches[0] : (st.noteCount > 0 ? st.notes[0] : 60);
		gateSamplesRemaining = std::max(1, (int) (subDurSamples * subGateLen));
	}

	void playStepNotes(const std::vector<LiveNote>& notes, const CapStep* stPtr, const ProcessArgs& args, int64_t frame) {
		bool sounding = !notes.empty();
		clockPulse.trigger(0.002f);
		stepLightB = 1.f;
		float stepSeconds = lastStepSeconds;
		if (sounding) {
			float gateFrac = utClamp01(paramVal(GATE_LENGTH_PARAM));
			if (stPtr && stPtr->gateLengthOverride >= 0.f) gateFrac = utClampf(stPtr->gateLengthOverride, 0.02f, 1.f);
			int total = std::max(1, (int) std::round(stepSeconds * args.sampleRate));
			gateSamplesRemaining = std::max(1, (int) (total * gateFrac));
			if (stPtr) setupSubsteps(*stPtr, stepSeconds, args, true);
			// Glissando setup (loop playback)
			if (stPtr && stPtr->glideTime > 0.f) {
				int topMidi = notes.back().midi;
				glideFromV = lastPitchVolts;
				glideToV = ((float) topMidi - 60.f) / 12.f;
				glideDurSamples = std::max(0, (int) std::round(stepSeconds * args.sampleRate * utClamp01(stPtr->glideTime)));
				glideTimer = glideDurSamples;
			} else {
				glideTimer = 0;
			}
		} else {
			gateSamplesRemaining = 0;
			subActive = false;
			glideTimer = 0;
		}
		emitMidiDiff(notes, frame);
	}

	void process(const ProcessArgs& args) override {
		float dt = 1.f / args.sampleRate;
		tfSyncSecondaries();
		if (tfApplyTrig.process(paramVal(TF_APPLY_PARAM) >= 0.5f)) applyTransform();
		if (tfTrigIn.process(connected(IN_TF_TRIGGER) ? inputs[IN_TF_TRIGGER].getVoltage() : 0.f)) applyTransform();
		if (captureBtnTrig.process(paramVal(CAPTURE_PARAM) >= 0.5f)) startCapture();
		if (captureTrigIn.process(connected(IN_CAPTURE_TRIG) ? inputs[IN_CAPTURE_TRIG].getVoltage() : 0.f)) startCapture();
		if (transUpTrig.process(paramVal(LIVE_TRANSPOSE_UP_PARAM) >= 0.5f)) stepLiveTranspose(+1);
		if (transDownTrig.process(paramVal(LIVE_TRANSPOSE_DOWN_PARAM) >= 0.5f)) stepLiveTranspose(-1);

		int mp = modeParam();
		if (!captureActive && mp == MODE_CAPTURE && lastModeParam != MODE_CAPTURE) startCapture();
		lastModeParam = mp;

		processMidi(args.frame);

		bool runInHigh = connected(IN_RUN) && inputs[IN_RUN].getVoltage() >= 1.f;
		bool running = paramVal(RUN_PARAM) > 0.5f || runInHigh;


		bool clockPatched = connected(IN_CLOCK);
		bool stepNow = false;
		if (running) {
			if (clockPatched) {
				stepNow = clockTrig.process(inputs[IN_CLOCK].getVoltage());
			} else {
				double hz = (double) effTempoBpm() / 60.0 * 4.0;
				phase += hz * args.sampleTime;
				if (phase >= 1.0) { phase -= 1.0; stepNow = true; }
			}
		} else {
			phase = 0.0;
			pendingStepTrigger = 0;
			gateSamplesRemaining = 0;
			subActive = false;
			glideTimer = 0;
			midiAllNotesOff(args.frame);
		}
		samplesSinceLastStep += 1.0;

		auto fireStep = [&]() {
			// Measure step duration for gate/glide timing.
			float measured = (float) (samplesSinceLastStep / std::max(1.f, args.sampleRate));
			if (measured >= 0.001f && measured <= 10.f) lastStepSeconds = measured;
			else lastStepSeconds = 60.f / effTempoBpm() / 4.f;
			samplesSinceLastStep = 0.0;
			swingStepCount++;

			int mode = effectiveMode();

			if (captureActive) {
				std::vector<LiveNote> raw;
				collectLiveRawNotes(raw);
				std::vector<LiveNote> processed = processLiveNotes(raw);
				if (capPos < MAX_STEPS) {
					snapshotIntoStep(buffer[capPos], lanes[capPos], processed);
				}
				// Monitor processed output while capturing.
				lastLiveOut = processed;
				playStepNotes(processed, nullptr, args, args.frame);
				capPos++;
				int capLenSteps = lengthBars() * 16;
				if (capPos >= capLenSteps) {
					recordedSteps = capPos;
					captureActive = false;
					params[MODE_PARAM].setValue((float) MODE_LOOP);
					playPos = 0;
				}
				for (int c = 0; c < 128; c++) ccDirty[c] = false;
				return;
			}

			if (mode == MODE_LOOP) {
				int plen = playSteps();
				int prev = playPos;
				playPos++;
				bool cycle = false;
				if (playPos >= plen) { playPos = 0; cycle = true; }
				if (cycle) {
					eocPulse.trigger(0.01f);
					if (paramVal(TF_AUTO_APPLY_PARAM) > 0.5f) applyTransform();
				}
				(void) prev;
				if (paramVal(OVERDUB_PARAM) > 0.5f) {
					std::vector<LiveNote> raw;
					collectLiveRawNotes(raw);
					std::vector<LiveNote> processed = processLiveNotes(raw);
					snapshotIntoStep(buffer[playPos], lanes[playPos], processed);
					for (int c = 0; c < 128; c++) ccDirty[c] = false;
				}
				const CapStep& st = buffer[playPos];
				std::vector<LiveNote> notes;
				for (int i = 0; i < st.noteCount && i < MAX_NOTES; i++)
					notes.push_back({st.notes[i], st.vels[i]});
				// CC lane events for this step update live CC state and MIDI stream.
				for (int k = 0; k < lanes[playPos].n; k++) {
					int cc = lanes[playPos].cc[k];
					int val = lanes[playPos].val[k];
					lastCcLive[cc] = (float) val;
					emitMidiCc(cc, val, args.frame);
				}
				playStepNotes(notes, &st, args, args.frame);
			} else {
				// Live mode: processed pass-through.
				std::vector<LiveNote> raw;
				collectLiveRawNotes(raw);
				std::vector<LiveNote> processed = processLiveNotes(raw);
				lastLiveOut = processed;
				if (paramVal(LIVE_ARPEGGIATE_PARAM) > 0.5f && !processed.empty()) {
					// Live arpeggiation handled by sub-step machinery below via a temp step.
					CapStep tmp;
					tmp.noteCount = utClampi((int) processed.size(), 0, MAX_NOTES);
					for (int i = 0; i < tmp.noteCount; i++) { tmp.notes[i] = processed[(size_t) i].midi; tmp.vels[i] = processed[(size_t) i].vel; }
					int perNote = 2 + secIndexFromSettings(TF_ARPEGGIO, 1, 3);
					int rangeDeg = secIndexFromSettings(TF_ARPEGGIO, 2, 16);
					int shape = secIndexFromSettings(TF_ARPEGGIO, 0, 8);
					tmp.arpCount = (uint8_t) perNote;
					int poolN = std::max(1, std::min(tmp.noteCount, rangeDeg + 1));
					for (int j = 0; j < perNote && j < 4; j++) {
						int wi = arpWalkIndex(shape, j, poolN);
						tmp.arpPitches[j] = processed[(size_t) utClampi(wi, 0, tmp.noteCount - 1)].midi;
					}
					playStepNotes(processed, &tmp, args, args.frame);
				} else {
					playStepNotes(processed, nullptr, args, args.frame);
				}
				for (int c = 0; c < 128; c++) {
					if (ccDirty[c]) {
						emitMidiCc(c, (int) std::round(lastCcLive[c]), args.frame);
						ccDirty[c] = false;
					}
				}
			}
		};

		if (stepNow && running) {
			int delaySamples = 0;
			if (effectiveMode() == MODE_LOOP) {
				int plen = playSteps();
				int target = (playPos + 1) % std::max(1, plen);
				float warp = (recordedSteps > 0) ? buffer[utClampi(target, 0, MAX_STEPS - 1)].warpOffset : 0.f;
				if (warp > 0.f)
					delaySamples += (int) std::round(utClampf(warp, 0.f, 1.f) * lastStepSeconds * args.sampleRate);
			}
			pendingStepTrigger = std::max(0, delaySamples);
			if (pendingStepTrigger == 0) fireStep();
		}
		if (pendingStepTrigger > 0) {
			pendingStepTrigger--;
			if (pendingStepTrigger == 0 && running) fireStep();
		}
		if (resetTrig.process(connected(IN_RESET) ? inputs[IN_RESET].getVoltage() : 0.f)) doResetPosition();
		if (resetBtnTrig.process(paramVal(RESET_BUTTON_PARAM) >= 0.5f)) doResetPosition();

		// Sub-step advance (chop repeats / arpeggio subdivisions).
		if (running && subActive) {
			subTimer--;
			if (subTimer <= 0) {
				subIdx++;
				if (subIdx >= subTotal) {
					subActive = false;
				} else {
					float jit = subIsArp ? 1.f : 1.f + (rnd01() - 0.5f) * 2.f * subChopVar;
					subTimer = std::max(1, (int) (subDurSamples * jit));
					bool dropped = !subIsArp && ((subChopMask >> subIdx) & 1);
					if (!dropped) {
						if (subIsArp) subMidi = subPitches[subIdx];
						gateSamplesRemaining = std::max(1, (int) (subDurSamples * subGateLen));
						// MIDI diff for arp pitch change; chop repeats same pitches (no diff needed).
						if (subIsArp) {
							std::vector<LiveNote> one = {{subMidi, 0.8f}};
							emitMidiDiff(one, args.frame);
						}
					} else {
						gateSamplesRemaining = 0;
					}
				}
			}
		}

		bool gateOn = running && gateSamplesRemaining > 0;
		if (gateSamplesRemaining > 0) gateSamplesRemaining--;

		// Pitch / velocity outputs from the current sounding set.
		float pitchV = lastPitchVolts;
		float velV = 0.f;
		int modeNow = effectiveMode();
		if (modeNow == MODE_LOOP) {
			const CapStep& st = buffer[utClampi(playPos, 0, MAX_STEPS - 1)];
			if (st.noteCount > 0) {
				int topMidi = subActive ? subMidi : st.notes[utClampi(st.noteCount - 1, 0, MAX_NOTES - 1)];
				pitchV = ((float) topMidi - 60.f) / 12.f;
				float mx = 0.f;
				for (int i = 0; i < st.noteCount; i++) mx = std::max(mx, st.vels[i]);
				velV = mx * 10.f;
			}
		} else {
			// Live / capture monitoring: pitch from the last fired processed set.
			if (!lastLiveOut.empty()) {
				int topMidi = subActive ? subMidi : lastLiveOut.back().midi;
				pitchV = ((float) topMidi - 60.f) / 12.f;
				float mx = 0.f;
				for (auto& n : lastLiveOut) mx = std::max(mx, n.vel);
				velV = mx * 10.f;
			} else if (subActive) {
				pitchV = ((float) subMidi - 60.f) / 12.f;
			}
		}
		if (glideTimer > 0 && glideDurSamples > 0 && !subActive) {
			float t = 1.f - (float) glideTimer / (float) glideDurSamples;
			pitchV = glideFromV + (glideToV - glideFromV) * t;
			glideTimer--;
		}
		lastPitchVolts = pitchV;
		stepLightB = stepLightB > dt * 5.f ? stepLightB - dt * 5.f : 0.f;
		lights[STEP_LIGHT].setBrightness(stepLightB);

		outputs[OUT_PITCH].setVoltage(running ? utClampf(pitchV, -10.f, 10.f) : 0.f);
		outputs[OUT_GATE].setVoltage(gateOn ? 10.f : 0.f);
		outputs[OUT_VELOCITY].setVoltage(running ? utClampf(velV, 0.f, 10.f) : 0.f);
		outputs[OUT_CC_A].setVoltage(ccOutputVolts(CC_A_SELECT_PARAM, CC_A_ATTEN_PARAM));
		outputs[OUT_CC_B].setVoltage(ccOutputVolts(CC_B_SELECT_PARAM, CC_B_ATTEN_PARAM));
		outputs[OUT_EOC].setVoltage(eocPulse.process(dt) ? 10.f : 0.f);
		outputs[OUT_CLOCK].setVoltage(clockPulse.process(dt) ? 10.f : 0.f);
		prevRunning = running;
	}

	void doResetPosition() {
		playPos = 0;
		capPos = 0;
		phase = 0.0;
		subActive = false;
		glideTimer = 0;
		gateSamplesRemaining = 0;
		pendingStepTrigger = 0;
	}
	int secIndexFromSettings(int tf, int slot, int maxOpt) {
		return utClampi((int) std::round(tfSettings[(size_t) utClampi(tf, 0, TF_KIND_LEN - 1)].sec[slot]), 0, std::max(0, maxOpt - 1));
	}
	float ccOutputVolts(int selParam, int attenParam) {
		int cc = paramInt(selParam, 0, 127);
		float atten = utClampf(paramVal(attenParam), -1.f, 1.f);
		return utClampf(lastCcLive[cc] / 127.f * 10.f * atten, -10.f, 10.f);
	}
	void stepLiveTranspose(int dir) {
		bool octMode = paramVal(LIVE_TRANSPOSE_UNIT_PARAM) > 0.5f;
		int step = octMode ? 12 : 1;
		int v = (int) std::round(paramVal(LIVE_TRANSPOSE_PARAM)) + dir * step;
		params[LIVE_TRANSPOSE_PARAM].setValue((float) utClampi(v, -24, 24));
	}

	std::string getStatusText() {
		int mode = effectiveMode();
		const char* modeName = mode == MODE_CAPTURE ? "Capturing" : (mode == MODE_LOOP ? "Loop" : "Live");
		if (captureActive) {
			int bar = utClampi(capPos / 16 + 1, 1, 8);
			return string::f("Capturing bar %d of %d", bar, lengthBars());
		}
		int tf = tfIndex();
		static const char* tfNames[TF_KIND_LEN] = {"Recombine", "Chop", "Connect", "Span", "Time Warp", "Quantize", "Glissando", "Arpeggio"};
		return string::f("Step %d Bar %d %s %d bars %s",
			(playPos % 16) + 1, (playPos / 16) + 1, modeName, lengthBars(), tfNames[utClampi(tf, 0, TF_KIND_LEN - 1)]);
	}

	void onReset() override {
		Module::onReset();
		for (auto& b : buffer) b = CapStep();
		for (auto& l : lanes) l = CcLane();
		recordedSteps = 0;
		playPos = 0;
		capPos = 0;
		captureActive = false;
		subActive = false;
		glideTimer = 0;
		gateSamplesRemaining = 0;
		heldMidi.clear();
		for (int m = 0; m < 128; m++) { midiActiveNotes[m] = false; lastCcLive[m] = 0.f; ccDirty[m] = false; }
		hasUndo = false;
		lastTransform = 0;
	}

	void pushUndo(const std::string& name, json_t* oldJ) {
		if (!APP || !APP->history || !oldJ) { if (oldJ) json_decref(oldJ); return; }
		json_t* newJ = dataToJson();
		history::ModuleChange* h = new history::ModuleChange;
		h->moduleId = id;
		h->name = name;
		h->oldModuleJ = oldJ;
		h->newModuleJ = newJ;
		APP->history->push(h);
	}

	json_t* dataToJson() override {
		json_t* rootJ = json_object();
		json_object_set_new(rootJ, "formatVersion", json_integer(1));
		json_object_set_new(rootJ, "recordedSteps", json_integer(recordedSteps));
		json_object_set_new(rootJ, "midiInChannel", json_integer(midiInChannel));
		json_object_set_new(rootJ, "midiOutChannel", json_integer(midiOutChannel));
		if (auto* j = midiInput.toJson()) json_object_set_new(rootJ, "midiInput", j);
		if (auto* j = midiOutput.toJson()) json_object_set_new(rootJ, "midiOutput", j);
		if (customScale.loaded) {
			json_t* o = json_object();
			json_object_set_new(o, "name", json_string(customScale.name.c_str()));
			json_object_set_new(o, "period", json_real(customScale.period));
			json_t* arr = json_array();
			for (float d : customScale.degrees) json_array_append_new(arr, json_real(d));
			json_object_set_new(o, "degrees", arr);
			json_object_set_new(rootJ, "customScale", o);
		}
		json_t* stepsJ = json_array();
		for (int i = 0; i < MAX_STEPS; i++) {
			const CapStep& st = buffer[i];
			json_t* o = json_object();
			json_t* notesJ = json_array();
			for (int k = 0; k < st.noteCount && k < MAX_NOTES; k++) {
				json_t* no = json_object();
				json_object_set_new(no, "m", json_integer(st.notes[k]));
				json_object_set_new(no, "v", json_real(st.vels[k]));
				json_array_append_new(notesJ, no);
			}
			json_object_set_new(o, "notes", notesJ);
			json_t* laneJ = json_array();
			for (int k = 0; k < lanes[i].n; k++) {
				json_t* e = json_array();
				json_array_append_new(e, json_integer(lanes[i].cc[k]));
				json_array_append_new(e, json_integer(lanes[i].val[k]));
				json_array_append_new(laneJ, e);
			}
			json_object_set_new(o, "cc", laneJ);
			json_object_set_new(o, "gl", json_real(st.gateLengthOverride));
			json_object_set_new(o, "warp", json_real(st.warpOffset));
			json_object_set_new(o, "chop", json_integer(st.chopParts));
			json_object_set_new(o, "chopMask", json_integer(st.chopGapMask));
			json_object_set_new(o, "chopVar", json_real(st.chopVariation));
			json_object_set_new(o, "glide", json_real(st.glideTime));
			json_object_set_new(o, "arpCount", json_integer(st.arpCount));
			json_t* arpJ = json_array();
			for (int j = 0; j < 4; j++) json_array_append_new(arpJ, json_integer(st.arpPitches[j]));
			json_object_set_new(o, "arpPitches", arpJ);
			json_array_append_new(stepsJ, o);
		}
		json_object_set_new(rootJ, "steps", stepsJ);
		json_t* secJ = json_array();
		for (int k = 0; k < TF_KIND_LEN; k++) {
			json_t* o = json_array();
			for (int s = 0; s < 3; s++) json_array_append_new(o, json_real(tfSettings[(size_t) k].sec[s]));
			json_array_append_new(secJ, o);
		}
		json_object_set_new(rootJ, "tfSec", secJ);
		return rootJ;
	}

	void dataFromJson(json_t* rootJ) override {
		if (!rootJ) return;
		// Reset loaded data structures first so partial/short saves cannot leave stale steps behind.
		for (auto& b : buffer) b = CapStep();
		for (auto& l : lanes) l = CcLane();
		for (size_t k = 0; k < (size_t) TF_KIND_LEN; k++)
			for (int s = 0; s < 3; s++) tfSettings[k].sec[s] = 0.f;
		customScale = ScaleData();
		recordedSteps = 0;
		midiInChannel = 0;
		midiOutChannel = 0;
		json_t* v;
		if ((v = json_object_get(rootJ, "recordedSteps")) && json_is_integer(v)) recordedSteps = utClampi((int) json_integer_value(v), 0, MAX_STEPS);
		if ((v = json_object_get(rootJ, "midiInChannel")) && json_is_integer(v)) midiInChannel = utClampi((int) json_integer_value(v), 0, 16);
		if ((v = json_object_get(rootJ, "midiOutChannel")) && json_is_integer(v)) midiOutChannel = utClampi((int) json_integer_value(v), 0, 15);
		if ((v = json_object_get(rootJ, "midiInput"))) midiInput.fromJson(v);
		if ((v = json_object_get(rootJ, "midiOutput"))) midiOutput.fromJson(v);
		if ((v = json_object_get(rootJ, "customScale")) && json_is_object(v)) {
			ScaleData tmp;
			tmp.loaded = true;
			json_t* nm = json_object_get(v, "name");
			if (nm && json_is_string(nm)) tmp.name = json_string_value(nm);
			json_t* per = json_object_get(v, "period");
			if (per && json_is_number(per)) tmp.period = (float) json_number_value(per);
			json_t* degs = json_object_get(v, "degrees");
			if (degs && json_is_array(degs)) {
				size_t n = std::min(json_array_size(degs), (size_t) 129);
				for (size_t i = 0; i < n; i++) {
					json_t* d = json_array_get(degs, i);
					if (d && json_is_number(d)) tmp.degrees.push_back((float) json_number_value(d));
				}
			}
			if (!tmp.degrees.empty() && tmp.period > 0.f) customScale = tmp;
		}
		json_t* stepsJ = json_object_get(rootJ, "steps");
		if (stepsJ && json_is_array(stepsJ)) {
			size_t n = std::min(json_array_size(stepsJ), (size_t) MAX_STEPS);
			for (size_t i = 0; i < n; i++) {
				json_t* o = json_array_get(stepsJ, i);
				CapStep st;
				CcLane lane;
				if (o && json_is_object(o)) {
					json_t* notesJ = json_object_get(o, "notes");
					if (notesJ && json_is_array(notesJ)) {
						size_t nn = std::min(json_array_size(notesJ), (size_t) MAX_NOTES);
						st.noteCount = (int) nn;
						for (size_t k = 0; k < nn; k++) {
							json_t* no = json_array_get(notesJ, k);
							if (no && json_is_object(no)) {
								json_t* mm = json_object_get(no, "m");
								json_t* vv = json_object_get(no, "v");
								if (mm && json_is_integer(mm)) st.notes[k] = utClampi((int) json_integer_value(mm), 0, 127);
								if (vv && json_is_number(vv)) st.vels[k] = utClamp01((float) json_number_value(vv));
							}
						}
					}
					json_t* laneJ = json_object_get(o, "cc");
					if (laneJ && json_is_array(laneJ)) {
						size_t ln = std::min(json_array_size(laneJ), (size_t) 16);
						lane.n = (uint8_t) ln;
						for (size_t k = 0; k < ln; k++) {
							json_t* e = json_array_get(laneJ, k);
							if (e && json_is_array(e) && json_array_size(e) >= 2) {
								lane.cc[k] = (uint8_t) utClampi((int) json_integer_value(json_array_get(e, 0)), 0, 127);
								lane.val[k] = (uint8_t) utClampi((int) json_integer_value(json_array_get(e, 1)), 0, 255);
							}
						}
					}
					json_t* f;
					if ((f = json_object_get(o, "gl")) && json_is_number(f)) st.gateLengthOverride = utClampf((float) json_number_value(f), -1.f, 1.f);
					if ((f = json_object_get(o, "warp")) && json_is_number(f)) st.warpOffset = utClampf((float) json_number_value(f), -1.f, 1.f);
					if ((f = json_object_get(o, "chop")) && json_is_integer(f)) st.chopParts = (uint8_t) utClampi((int) json_integer_value(f), 0, 255);
					if ((f = json_object_get(o, "chopMask")) && json_is_integer(f)) st.chopGapMask = (uint8_t) utClampi((int) json_integer_value(f), 0, 255);
					if ((f = json_object_get(o, "chopVar")) && json_is_number(f)) st.chopVariation = utClamp01((float) json_number_value(f));
					if ((f = json_object_get(o, "glide")) && json_is_number(f)) st.glideTime = utClamp01((float) json_number_value(f));
					if ((f = json_object_get(o, "arpCount")) && json_is_integer(f)) st.arpCount = (uint8_t) utClampi((int) json_integer_value(f), 0, 4);
					json_t* ap = json_object_get(o, "arpPitches");
					if (ap && json_is_array(ap)) {
						size_t an = std::min(json_array_size(ap), (size_t) 4);
						for (size_t j = 0; j < an; j++) {
							json_t* vv = json_array_get(ap, j);
							if (vv && json_is_integer(vv)) st.arpPitches[j] = utClampi((int) json_integer_value(vv), 0, 127);
						}
					}
				}
				buffer[i] = st;
				lanes[i] = lane;
			}
		}
		json_t* secJ = json_object_get(rootJ, "tfSec");
		if (secJ && json_is_array(secJ)) {
			size_t kn = std::min(json_array_size(secJ), (size_t) TF_KIND_LEN);
			for (size_t k = 0; k < kn; k++) {
				json_t* o = json_array_get(secJ, k);
				if (!o || !json_is_array(o)) continue;
				size_t sn = std::min(json_array_size(o), (size_t) 3);
				for (size_t s = 0; s < sn; s++) {
					json_t* vv = json_array_get(o, s);
					if (vv && json_is_number(vv)) tfSettings[k].sec[s] = utClampf((float) json_number_value(vv), 0.f, 15.f);
				}
			}
		}
		lastTransform = tfIndex();
		for (int s = 0; s < 3; s++)
			params[TF_SEC1_PARAM + s].setValue(tfSettings[(size_t) lastTransform].sec[s]);
	}

	void exportConfigDialog() {
		json_t* rootJ = json_object();
		json_object_set_new(rootJ, "plugin", json_string("TropicLoop"));
		json_object_set_new(rootJ, "module", json_string("Tropic Loop"));
		json_object_set_new(rootJ, "formatVersion", json_integer(1));
		json_object_set_new(rootJ, "data", dataToJson());
		json_t* pars = json_array();
		for (int i = 0; i < PARAMS_LEN; i++) {
			json_t* o = json_object();
			json_object_set_new(o, "id", json_integer(i));
			json_object_set_new(o, "value", json_real(params[i].getValue()));
			json_array_append_new(pars, o);
		}
		json_object_set_new(rootJ, "params", pars);
		char* path = osdialog_file(OSDIALOG_SAVE, NULL, "tropic-loop-config.json", NULL);
		if (!path) { json_decref(rootJ); return; }
		FILE* f = std::fopen(path, "w");
		if (f) {
			char* js = json_dumps(rootJ, JSON_INDENT(2));
			if (js) { std::fputs(js, f); free(js); }
			std::fclose(f);
		}
		free(path);
		json_decref(rootJ);
	}
	bool importConfigDialog() {
		char* path = osdialog_file(OSDIALOG_OPEN, NULL, NULL, NULL);
		if (!path) return false;
		json_error_t error;
		json_t* rootJ = json_load_file(path, 0, &error);
		free(path);
		if (!rootJ) return false;
		json_t* oldJ = dataToJson();
		json_t* pars = json_object_get(rootJ, "params");
		if (pars && json_is_array(pars)) {
			size_t n = json_array_size(pars);
			for (size_t i = 0; i < n; i++) {
				json_t* o = json_array_get(pars, i);
				if (!o || !json_is_object(o)) continue;
				json_t* idJ = json_object_get(o, "id");
				json_t* valJ = json_object_get(o, "value");
				if (idJ && json_is_integer(idJ) && valJ && json_is_number(valJ)) {
					int id = (int) json_integer_value(idJ);
					if (id >= 0 && id < PARAMS_LEN)
						params[id].setValue((float) json_number_value(valJ));
				}
			}
		}
		json_t* dataJ = json_object_get(rootJ, "data");
		if (dataJ && json_is_object(dataJ)) dataFromJson(dataJ);
		else dataFromJson(rootJ);
		pushUndo("import Tropic Loop config", oldJ);
		return true;
	}
};

struct ReadOnlyTextField : ui::TextField {
	std::string lockedText;
	void setLockedText(const std::string& s) {
		if (lockedText == s) return;
		lockedText = s;
		setText(s);
	}
	void step() override {
		if (text != lockedText)
			setText(lockedText);
		ui::TextField::step();
	}
	void onSelectText(const SelectTextEvent& e) override { (void) e; }

	// Read-only status display: never become Rack's selected widget, because
	// while a ui::TextField is selected RackAccess disables its keyboard
	// commands, including Command+Enter for the module menu.
	void onButton(const ButtonEvent& e) override {
		if (e.button == GLFW_MOUSE_BUTTON_LEFT) {
			// Consuming with a NULL target makes EventState clear selectedWidget.
			e.consume(NULL);
			return;
		}
		if (e.button == GLFW_MOUSE_BUTTON_RIGHT && e.action == GLFW_PRESS) {
			// Right-clicking a read-only status display opens the module menu.
			if (ModuleWidget* mw = getAncestorOfType<ModuleWidget>()) {
				if (mw->module) {
					mw->createContextMenu();
					e.consume(this);
					return;
				}
			}
		}
		ui::TextField::onButton(e);
	}

	void onSelectKey(const SelectKeyEvent& e) override {
		// If this field was selected earlier, restore the module menu shortcut.
		bool menuKey = e.isKeyCommand(GLFW_KEY_ENTER, RACK_MOD_CTRL)
			|| e.isKeyCommand(GLFW_KEY_KP_ENTER, RACK_MOD_CTRL);
#if defined ARCH_MAC
		menuKey = menuKey || e.isKeyCommand(GLFW_KEY_ENTER, GLFW_MOD_CONTROL)
			|| e.isKeyCommand(GLFW_KEY_KP_ENTER, GLFW_MOD_CONTROL);
#endif
		if (e.action == GLFW_PRESS && menuKey) {
			APP->event->setSelectedWidget(NULL);
			if (ModuleWidget* mw = getAncestorOfType<ModuleWidget>())
				mw->createContextMenu();
			e.consume(this);
			return;
		}
		ui::TextField::onSelectKey(e);
	}
};


struct TropicLoopWidget : ModuleWidget {
	ReadOnlyTextField* statusField = NULL;

	void step() override {
		ModuleWidget::step();
		auto* m = dynamic_cast<TropicLoop*>(module);
		if (m && statusField) {
			std::string s = m->getStatusText();
			if (s != statusField->lockedText)
				statusField->setLockedText(s);
		}
	}

	TropicLoopWidget(TropicLoop* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/TropicLoop.svg")));
		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		// Header: mode, run, capture, overdub, step light
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(45.f, 36.f), module, TropicLoop::MODE_PARAM));
		addParam(createParamCentered<CKSS>(Vec(110.f, 36.f), module, TropicLoop::RUN_PARAM));
		addParam(createParamCentered<VCVButton>(Vec(175.f, 36.f), module, TropicLoop::CAPTURE_PARAM));
		addParam(createParamCentered<CKSS>(Vec(240.f, 36.f), module, TropicLoop::OVERDUB_PARAM));
		addParam(createParamCentered<VCVButton>(Vec(330.f, 36.f), module, TropicLoop::RESET_BUTTON_PARAM));
		addChild(createLightCentered<MediumLight<GreenLight>>(Vec(285.f, 36.f), module, TropicLoop::STEP_LIGHT));

		// Transport: tempo, length, gate length
		addParam(createParamCentered<RoundBlackKnob>(Vec(50.f, 72.f), module, TropicLoop::TEMPO_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(130.f, 72.f), module, TropicLoop::LENGTH_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(210.f, 72.f), module, TropicLoop::GATE_LENGTH_PARAM));

		// Status field after transport band
		statusField = createWidget<ReadOnlyTextField>(Vec(20.f, 92.f));
		statusField->box.size = Vec(380.f, 20.f);
		statusField->placeholder = "Step Bar status";
		statusField->setLockedText(module ? module->getStatusText() : "Step 1 Bar 1 Live 2 bars Recombine");
		addChild(statusField);

		// Transform group
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(40.f, 132.f), module, TropicLoop::TF_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(95.f, 132.f), module, TropicLoop::TF_AMOUNT_PARAM));
		addParam(createParamCentered<CKSS>(Vec(145.f, 132.f), module, TropicLoop::TF_AUTO_APPLY_PARAM));
		addParam(createParamCentered<VCVButton>(Vec(195.f, 132.f), module, TropicLoop::TF_APPLY_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(250.f, 132.f), module, TropicLoop::TF_SEC1_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(305.f, 132.f), module, TropicLoop::TF_SEC2_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(360.f, 132.f), module, TropicLoop::TF_SEC3_PARAM));

		// Live processing row 1
		addParam(createParamCentered<RoundBlackKnob>(Vec(45.f, 166.f), module, TropicLoop::LIVE_DRYWET_PARAM));
		addParam(createParamCentered<CKSS>(Vec(105.f, 166.f), module, TropicLoop::LIVE_QUANTIZE_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(165.f, 166.f), module, TropicLoop::LIVE_SCALE_PARAM));
		addParam(createParamCentered<CKSS>(Vec(225.f, 166.f), module, TropicLoop::LIVE_ARPEGGIATE_PARAM));

		// Live transpose cluster + probability
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(50.f, 200.f), module, TropicLoop::LIVE_TRANSPOSE_PARAM));
		addParam(createParamCentered<CKSS>(Vec(115.f, 200.f), module, TropicLoop::LIVE_TRANSPOSE_UNIT_PARAM));
		addParam(createParamCentered<VCVButton>(Vec(160.f, 200.f), module, TropicLoop::LIVE_TRANSPOSE_UP_PARAM));
		addParam(createParamCentered<VCVButton>(Vec(195.f, 200.f), module, TropicLoop::LIVE_TRANSPOSE_DOWN_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(260.f, 200.f), module, TropicLoop::LIVE_PROBABILITY_PARAM));

		// CC assign section
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(50.f, 234.f), module, TropicLoop::CC_A_SELECT_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(115.f, 234.f), module, TropicLoop::CC_A_ATTEN_PARAM));
		addParam(createParamCentered<RoundBlackSnapKnob>(Vec(180.f, 234.f), module, TropicLoop::CC_B_SELECT_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(Vec(245.f, 234.f), module, TropicLoop::CC_B_ATTEN_PARAM));

		// Jacks row 1: inputs
		addInput(createInputCentered<PJ301MPort>(Vec(32.f, 296.f), module, TropicLoop::IN_CLOCK));
		addInput(createInputCentered<PJ301MPort>(Vec(84.f, 296.f), module, TropicLoop::IN_RUN));
		addInput(createInputCentered<PJ301MPort>(Vec(136.f, 296.f), module, TropicLoop::IN_RESET));
		addInput(createInputCentered<PJ301MPort>(Vec(188.f, 296.f), module, TropicLoop::IN_GATE));
		addInput(createInputCentered<PJ301MPort>(Vec(240.f, 296.f), module, TropicLoop::IN_PITCH));
		addInput(createInputCentered<PJ301MPort>(Vec(292.f, 296.f), module, TropicLoop::IN_CAPTURE_TRIG));
		addInput(createInputCentered<PJ301MPort>(Vec(344.f, 296.f), module, TropicLoop::IN_TF_TRIGGER));
		addInput(createInputCentered<PJ301MPort>(Vec(396.f, 296.f), module, TropicLoop::IN_TEMPO_CV));
		// Jacks row 2: outputs
		addOutput(createOutputCentered<PJ301MPort>(Vec(32.f, 334.f), module, TropicLoop::OUT_PITCH));
		addOutput(createOutputCentered<PJ301MPort>(Vec(84.f, 334.f), module, TropicLoop::OUT_GATE));
		addOutput(createOutputCentered<PJ301MPort>(Vec(136.f, 334.f), module, TropicLoop::OUT_VELOCITY));
		addOutput(createOutputCentered<PJ301MPort>(Vec(188.f, 334.f), module, TropicLoop::OUT_CC_A));
		addOutput(createOutputCentered<PJ301MPort>(Vec(240.f, 334.f), module, TropicLoop::OUT_CC_B));
		addOutput(createOutputCentered<PJ301MPort>(Vec(292.f, 334.f), module, TropicLoop::OUT_EOC));
		addOutput(createOutputCentered<PJ301MPort>(Vec(344.f, 334.f), module, TropicLoop::OUT_CLOCK));
	}

	void appendContextMenu(Menu* menu) override {
		auto* m = dynamic_cast<TropicLoop*>(module);
		if (!m) return;
		menu->addChild(new MenuSeparator);
		menu->addChild(createSubmenuItem("MIDI input device", m->midiInput.getDeviceName(m->midiInput.deviceId), [=](Menu* sub) {
			appendMidiMenu(sub, &m->midiInput);
		}));
		menu->addChild(createSubmenuItem("MIDI input channel", m->midiInChannel == 0 ? "Omni" : string::f("%d", m->midiInChannel), [=](Menu* sub) {
			sub->addChild(createMenuItem("Omni (any channel)", m->midiInChannel == 0 ? "On" : "", [=]() { m->midiInChannel = 0; }));
			for (int c = 1; c <= 16; c++)
				sub->addChild(createMenuItem(string::f("Channel %d", c), m->midiInChannel == c ? "On" : "", [=]() { m->midiInChannel = c; }));
		}));
		menu->addChild(createSubmenuItem("MIDI output device", m->midiOutput.getDeviceName(m->midiOutput.deviceId), [=](Menu* sub) {
			appendMidiMenu(sub, &m->midiOutput);
		}));
		menu->addChild(createSubmenuItem("MIDI output channel", string::f("%d", m->midiOutChannel + 1), [=](Menu* sub) {
			for (int c = 1; c <= 16; c++)
				sub->addChild(createMenuItem(string::f("Channel %d", c), m->midiOutChannel == c - 1 ? "On" : "", [=]() { m->midiOutChannel = c - 1; }));
		}));
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuItem("Undo last transformation", "", [=]() { m->undoLast(); }));
		menu->addChild(createMenuItem("Load custom Scala scale (.scl)...", "", [=]() { loadCustomScaleDialog(m); }));
		menu->addChild(createMenuItem("Export config JSON...", "", [=]() { m->exportConfigDialog(); }));
		menu->addChild(createMenuItem("Import config JSON...", "", [=]() { m->importConfigDialog(); }));
	}

	static void loadCustomScaleDialog(TropicLoop* m) {
		char* path = osdialog_file(OSDIALOG_OPEN, NULL, NULL, NULL);
		if (!path) return;
		FILE* f = std::fopen(path, "r");
		if (!f) { free(path); return; }
		std::string text;
		char buf[4096];
		size_t n;
		while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0)
			text.append(buf, n);
		std::fclose(f);
		free(path);
		ScaleData sc;
		std::string error;
		if (parseScalaText(text, sc, error)) {
			sc.loaded = true;
			m->customScale = sc;
			m->params[TropicLoop::LIVE_SCALE_PARAM].setValue(27.f);
		}
	}
};

Model* modelTropicLoop = createModel<TropicLoop, TropicLoopWidget>("TropicLoop");
