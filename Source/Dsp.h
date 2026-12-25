#pragma once
#include <array>
#include <cmath>
#include <complex>
#include <algorithm>

enum Type { Bell, LowShelf, HighShelf, LowCut, HighCut, Notch, BandPass, Tilt, FlatTilt, AllPass };
constexpr double kPi = 3.14159265358979323846;

// Filtro TPT/SVF: estable aunque se modulen los parametros
struct Section
{
    double g = 0.1, k = 1, m0 = 1, m1 = 0, m2 = 0;
    bool onePole = false;
    double run (double x, double* s) const
    {
        if (onePole)
        {
            const double v = (x - s[0]) * g / (1 + g), lp = v + s[0];
            s[0] = lp + v;
            return m0 * x + m2 * lp;
        }
        const double a1 = 1 / (1 + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const double v3 = x - s[1], v1 = a1 * s[0] + a2 * v3, v2 = s[1] + a2 * s[0] + a3 * v3;
        s[0] = 2 * v1 - s[0];
        s[1] = 2 * v2 - s[1];
        return m0 * x + m1 * v1 + m2 * v2;
    }
    std::complex<double> response (double f, double fs) const
    {
        const std::complex<double> p (0, std::tan (kPi * std::min (f, fs * 0.499) / fs) / g);
        if (onePole) return m0 + m2 / (p + 1.0);
        const auto d = p * p + k * p + 1.0;
        return m0 + m1 * p / d + m2 / d;
    }
};
using Sections = std::array<Section, 8>;

// slope: 6,12,18,24,36,48,72,96 dB/oct. Devuelve el numero de secciones
inline int design (Sections& s, int type, int slope, double f, double gainDb, double q, double fs)
{
    f = std::clamp (f, 10.0, fs * 0.49);
    const double g = std::tan (kPi * f / fs);
    const double A = std::pow (10.0, gainDb / 40.0), k = 1 / q;
    auto lowShelf  = [] (double gg, double a, double kk) { return Section { gg / std::sqrt (a), kk, 1, kk * (a - 1), a * a - 1 }; };
    auto highShelf = [] (double gg, double a, double kk) { return Section { gg * std::sqrt (a), kk, a * a, kk * (1 - a) * a, 1 - a * a }; };

    switch (type)
    {
        case Bell:      s[0] = { g, 1 / (q * A), 1, (A * A - 1) / (q * A), 0 }; return 1;
        case LowShelf:  s[0] = lowShelf (g, A, k); return 1;
        case HighShelf: s[0] = highShelf (g, A, k); return 1;
        case Notch:     s[0] = { g, k, 1, -k, 0 }; return 1;
        case BandPass:  s[0] = { g, k, 0, k, 0 }; return 1;
        case AllPass:   s[0] = { g, k, 1, -2 * k, 0 }; return 1;
        case Tilt:
        {
            const double h = std::pow (10.0, gainDb / 80.0);
            s[0] = lowShelf (g, 1 / h, 1.414);
            s[1] = highShelf (g, h, 1.414);
            return 2;
        }
        case FlatTilt:
        {
            const double h = std::pow (10.0, gainDb / 200.0);
            for (int i = 0; i < 5; ++i)
                s[(size_t) i] = highShelf (std::tan (kPi * std::clamp (f * std::pow (4.0, i - 2), 10.0, fs * 0.45) / fs), h, 2.0);
            s[5] = { g, 1, std::pow (10.0, -gainDb / 40.0), 0, 0 };
            return 6;
        }
        default: break;
    }
    // Cortes Butterworth; Q = 1 es respuesta plana, mayor = resonante
    static constexpr int orders[] = { 1, 2, 3, 4, 6, 8, 12, 16 };
    const int order = orders[std::clamp (slope, 0, 7)];
    const bool hp = type == LowCut;
    int n = 0;
    for (int i = 1; i <= order / 2; ++i)
    {
        double sq = 1 / (2 * std::sin ((2 * i - 1) * kPi / (2 * order)));
        if (i == 1) sq *= q;
        const double sk = 1 / sq;
        s[(size_t) n++] = hp ? Section { g, sk, 1, -sk, -1 } : Section { g, sk, 0, 0, 1 };
    }
    if (order % 2 == 1)
        s[(size_t) n++] = { g, 1, hp ? 1.0 : 0.0, 0, hp ? -1.0 : 1.0, true };
    return n;
}
