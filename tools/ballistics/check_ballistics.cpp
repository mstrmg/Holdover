// Checks HoldoverBallisticsMath.h against published trajectories.
// Build and run:  g++ -O2 -std=c++17 -I../../Holdover/Source/Holdover/Ballistics check_ballistics.cpp -o check && ./check
#include "HoldoverBallisticsMath.h"
#include <cstdio>
#include <initializer_list>
using namespace HoldoverBallisticsMath;

static const double Yd = 0.9144;

static void Table(const char* Name, EDragModel M, double Bc, double MvFps, double SightIn, double ZeroYd,
                  const double* RangesYd, int N, double WindMph, double TempC = 15.0, double PressPa = 101325.0, double Hum = 0.0)
{
	FFlight F; F.Model = M; F.BcKgM2 = Bc * KgM2PerLbIn2;
	F.AirDensity = AirDensity(TempC, PressPa, Hum); F.SoundSpeed = SpeedOfSound(TempC, Hum);
	const double Mv = MvFps / FpsPerMps, Sh = SightIn * MetresPerInch;
	const double Elev = SolveZeroElevation(F, Mv, Sh, ZeroYd * Yd);
	std::printf("\n%s  (BC %.3f %s, %.0f fps, rho %.4f, zero %.0f yd)\n", Name, Bc, M == EDragModel::G7 ? "G7" : "G1", MvFps, F.AirDensity, ZeroYd);
	std::printf("  range yd   drop in   drop MOA   wind in  wind MOA   vel fps   tof s\n");
	for (int i = 0; i < N; ++i)
	{
		const double R = RangesYd[i] * Yd;
		const FTrajectoryPoint P = FlyTo(F, Mv, Elev, R, Vec3(0, -WindMph / MphPerMps, 0));
		const double Drop = P.Height - Sh;  // relative to sight line (sight line parallel to... bore-to-target, small angle)
		const double Moa = Drop / R / (Pi / (180.0 * 60.0));
		std::printf("  %7.0f  %8.2f  %8.2f  %8.2f  %8.2f  %8.0f  %6.3f\n", RangesYd[i], Drop / MetresPerInch, Moa,
			P.Drift / MetresPerInch, P.Drift / R / (Pi / (180.0 * 60.0)), P.Speed * FpsPerMps, P.Time);
	}
}

int main()
{
	const double R1[] = { 100, 200, 300, 500, 800, 1000 };
	Table(".308 175 gr SMK", EDragModel::G7, 0.243, 2600, 1.5, 100, R1, 6, 10);
	const double R2[] = { 100, 200, 300, 400, 500 };
	Table("5.56 55 gr M193", EDragModel::G1, 0.243, 3240, 2.6, 100, R2, 5, 10);
	const double R3[] = { 25, 50, 75, 100, 150 };
	Table("9mm 124 gr FMJ", EDragModel::G1, 0.150, 1150, 0.6, 25, R3, 5, 10);
	Table(".45 230 gr FMJ", EDragModel::G1, 0.160, 835, 0.6, 25, R3, 5, 10);

	std::printf("\nAir: rho(15C, 1013hPa, 0%%) = %.4f (ICAO 1.2250)\n", AirDensity(15, 101325, 0));
	std::printf("Air: rho(59F, 29.53inHg, 78%%) army std metro ~1.2034: %.4f\n", AirDensity(15, 29.53 * 3386.389, 78));
	std::printf("Sound: 15C %.1f m/s (340.3), 25C %.1f\n", SpeedOfSound(15, 0), SpeedOfSound(25, 60));
	// Miller check: 175 SMK .308, 1.240 in, 1:10 twist, 2600 fps, std -> about 1.6-1.7
	std::printf("Sg 175 SMK 1:10 @2600: %.2f (Miller rule; stable above 1.4)\n", MillerStability(175, 0.308, 1.240, 10, 2600, 15, 101325));
	std::printf("Sg 77 gr OTM 1:12 @2750: %.2f (expect <1, unstable)\n", MillerStability(77, 0.224, 0.995, 12, 2750, 15, 101325));
	std::printf("Sg 77 gr OTM 1:7 @2750: %.2f (stable)\n", MillerStability(77, 0.224, 0.995, 7, 2750, 15, 101325));
	std::printf("Sg 55 gr 1:7 @3240: %.2f\n", MillerStability(55, 0.224, 0.750, 7, 3240, 15, 101325));
	std::printf("Pine 2x4 9mm 124: depth %.1f cm\n", 100*PenetrationDepth(0.00804, Pi*0.0045*0.0045, 360, 28e6, 500, 1.0));

	// The game's guns in the default woods weather (24 C, 65%, 1016 hPa at 250 m), 2 m/s wind from the left.
	struct G { const char* Name; EDragModel M; double Bc, Mv, SightCm, ZeroM, Grains, DiaIn, LenIn, Twist; };
	const G Guns[] = {
		{"M9 9mm 124 FMJ",      EDragModel::G1, 0.150, 360 + 0.25 * 3, 1.2, 25,  124, 0.355, 0.610, 10},
		{"1911 .45 230 FMJ",    EDragModel::G1, 0.170, 255 + 0.20 * 3, 1.3, 25,  230, 0.452, 0.675, 16},
		{"AK 7.62x39 123 FMJ",  EDragModel::G7, 0.138, 715 + 0.55 * 3, 5.5, 50,  123, 0.311, 1.045, 9.45},
		{"FAL 7.62x51 147 FMJ", EDragModel::G7, 0.200, 838 - 6.4 + 0.55 * 3, 6.0, 100, 147, 0.308, 1.130, 12},
		{"AR 5.56 55 FMJBT 16in", EDragModel::G7, 0.121, 990 - 4 * 8.5 + 0.6 * 3, 6.6, 50, 55, 0.224, 0.750, 7},
		{"M16 5.56 62 M855 20in", EDragModel::G7, 0.151, 945 + 0.6 * 3, 5.6, 50, 62, 0.224, 0.906, 7},
	};
	const double P = PressureAtAltitude(250, 101600);
	for (const G& g : Guns)
	{
		FFlight F; F.Model = g.M; F.BcKgM2 = g.Bc * KgM2PerLbIn2; F.AirDensity = AirDensity(24, P, 65); F.SoundSpeed = SpeedOfSound(24, 65);
		FFlight Std = F; Std.AirDensity = 1.225; Std.SoundSpeed = 340.3;
		const double Elev = SolveZeroElevation(Std, g.Mv, g.SightCm / 100, g.ZeroM);
		const double Sg = MillerStability(g.Grains, g.DiaIn, g.LenIn, g.Twist, g.Mv * FpsPerMps, 24, P);
		std::printf("\n%s: %.0f m/s, Sg %.2f, zero %.0f m (air %.3f)\n     m   drop cm  drift cm  m/s   tof\n", g.Name, g.Mv, Sg, g.ZeroM, F.AirDensity);
		for (double R : {10.0, 25.0, 50.0, 75.0, 100.0, 150.0})
		{
			const FTrajectoryPoint T = FlyTo(F, g.Mv, Elev, R, Vec3(0, 2.0, 0), Sg);
			std::printf("  %4.0f  %7.1f  %7.1f  %4.0f  %.3f\n", R, (T.Height - g.SightCm / 100) * 100, T.Drift * 100, T.Speed, T.Time);
		}
	}
	return 0;
}
