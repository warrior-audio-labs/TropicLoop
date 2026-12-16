#pragma once
#include "ScaleData.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <sstream>
#include <string>
#include <vector>

// Rack-free Scala .scl parser/writer for Quant8 (design §10). Pure
// text in, validated ScaleData out; file IO lives in the module.

static inline std::string trimStr(const std::string& s) {
	size_t a = 0;
	while (a < s.size() && std::isspace((unsigned char)s[a])) a++;
	size_t b = s.size();
	while (b > a && std::isspace((unsigned char)s[b - 1])) b--;
	return s.substr(a, b - a);
}

static inline bool parseScalaText(const std::string& text, ScaleData& out, std::string& error) {
	std::vector<std::string> lines;
	std::istringstream in(text);
	std::string raw;
	while (std::getline(in, raw)) {
		std::string t = trimStr(raw);
		if (!t.empty() && t[0] == '!')
			continue;
		lines.push_back(t);
	}
	if (lines.size() < 2) {
		error = "file too short";
		return false;
	}
	std::string name = lines[0];
	int count = -1;
	{
		std::istringstream ss(lines[1]);
		if (!(ss >> count) || count < 1 || count > 128) {
			error = "invalid note count";
			return false;
		}
	}
	std::vector<float> values;
	for (size_t li = 2; li < lines.size() && (int)values.size() < count; li++) {
		const std::string& line = lines[li];
		if (line.empty())
			continue;
		// First token only; trailing labels are ignored per spec.
		std::istringstream ss(line);
		std::string tok;
		ss >> tok;
		if (tok.empty())
			continue;
		float cents;
		if (tok.find('.') != std::string::npos) {
			try {
				size_t used = 0;
				cents = std::stof(tok, &used);
				if (used == 0) throw std::invalid_argument("pitch");
			} catch (...) {
				error = "invalid cents value";
				return false;
			}
		} else if (tok.find('/') != std::string::npos) {
			size_t slash = tok.find('/');
			if (tok.find('/', slash + 1) != std::string::npos) {
				error = "invalid ratio";
				return false;
			}
			try {
				float num = std::stof(tok.substr(0, slash));
				float den = std::stof(tok.substr(slash + 1));
				if (!(num > 0.f) || !(den > 0.f) || !std::isfinite(num) || !std::isfinite(den)) {
					error = "invalid ratio";
					return false;
				}
				cents = 1200.f * std::log2(num / den);
			} catch (...) {
				error = "invalid ratio";
				return false;
			}
		} else {
			try {
				float num = std::stof(tok);
				if (!(num > 0.f) || !std::isfinite(num)) {
					error = "invalid ratio";
					return false;
				}
				cents = 1200.f * std::log2(num);
			} catch (...) {
				error = "invalid pitch value";
				return false;
			}
		}
		if (!std::isfinite(cents)) {
			error = "non-finite pitch";
			return false;
		}
		values.push_back(cents);
	}
	if ((int)values.size() != count) {
		error = "pitch count mismatch";
		return false;
	}
	std::sort(values.begin(), values.end());
	out = ScaleData();
	out.name = name;
	out.loaded = true;
	out.degrees.push_back(0.f);
	for (float v : values) {
		if (std::fabs(v - out.degrees.back()) > 0.001f)
			out.degrees.push_back(v);
	}
	out.period = out.degrees.back() > 0.f ? out.degrees.back() : 1200.f;
	return true;
}

static inline std::string formatScalaText(const ScaleData& sc) {
	std::string s = "! Quant8\n!\n";
	s += sc.name.empty() ? "Quant8 scale" : sc.name;
	s += "\n";
	int count = (int)sc.degrees.size() - 1;
	if (count < 0)
		count = 0;
	s += std::to_string(count) + "\n!\n";
	char buf[64];
	for (size_t i = 1; i < sc.degrees.size(); i++) {
		std::snprintf(buf, sizeof(buf), "%.5f\n", (double)sc.degrees[i]);
		s += buf;
	}
	return s;
}
