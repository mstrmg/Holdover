#pragma once

// Plain exterior ballistics, free of engine types so it can be checked against
// published tables outside Unreal (tools/ballistics/check_ballistics.cpp).
// SI units throughout: metres, seconds, kilograms, kelvin, pascals.
//
// The model is a "modified point mass" solver, the same family that shooters'
// ballistic calculators use:
//   - drag from the standard G1 or G7 curve (drag coefficient against Mach number),
//     scaled by the bullet's ballistic coefficient and the real air density;
//   - air density and the speed of sound from temperature, pressure and humidity;
//   - drag works on the bullet's speed through the air, so wind pushes it;
//   - gravity, plus the Coriolis effect of the turning Earth;
//   - spin drift and aerodynamic jump from the rifling twist (Litz's fits);
//   - gyroscopic stability (Miller's rule): a bullet spun too slowly tumbles.

#include <cmath>
#include <cstddef>

namespace HoldoverBallisticsMath
{
	constexpr double Pi = 3.14159265358979323846;
	constexpr double GrainsPerKg = 15432.3584;
	constexpr double MetresPerInch = 0.0254;
	constexpr double FpsPerMps = 3.28083990;
	constexpr double MphPerMps = 2.23693629;
	/** 1 lb/in^2 (the unit ballistic coefficients are quoted in) in kg/m^2. */
	constexpr double KgM2PerLbIn2 = 703.069579;
	constexpr double EarthSpinRadPerSec = 7.2921159e-5;

	struct Vec3
	{
		double X = 0.0, Y = 0.0, Z = 0.0;
		Vec3() = default;
		Vec3(double InX, double InY, double InZ) : X(InX), Y(InY), Z(InZ) {}
		Vec3 operator+(const Vec3& O) const { return { X + O.X, Y + O.Y, Z + O.Z }; }
		Vec3 operator-(const Vec3& O) const { return { X - O.X, Y - O.Y, Z - O.Z }; }
		Vec3 operator*(double S) const { return { X * S, Y * S, Z * S }; }
		Vec3& operator+=(const Vec3& O) { X += O.X; Y += O.Y; Z += O.Z; return *this; }
		double Dot(const Vec3& O) const { return X * O.X + Y * O.Y + Z * O.Z; }
		Vec3 Cross(const Vec3& O) const { return { Y * O.Z - Z * O.Y, Z * O.X - X * O.Z, X * O.Y - Y * O.X }; }
		double Length() const { return std::sqrt(X * X + Y * Y + Z * Z); }
		Vec3 Normal() const { const double L = Length(); return L > 1e-12 ? *this * (1.0 / L) : Vec3(); }
	};

	enum class EDragModel { G1, G7 };

	// ------------------------------------------------------------------
	// Standard drag curves (drag coefficient against Mach number), as
	// published for the G1 (Ingalls/BRL "Form 1") and G7 reference projectiles.
	// ------------------------------------------------------------------

	struct FDragPoint { double Mach, Cd; };

	inline const FDragPoint* G1Table(std::size_t& OutCount)
	{
		static const FDragPoint T[] = {
			{0.00,0.2629},{0.05,0.2558},{0.10,0.2487},{0.15,0.2413},{0.20,0.2344},{0.25,0.2278},{0.30,0.2214},
			{0.35,0.2155},{0.40,0.2104},{0.45,0.2061},{0.50,0.2032},{0.55,0.2020},{0.60,0.2034},{0.70,0.2165},
			{0.725,0.2230},{0.75,0.2313},{0.775,0.2417},{0.80,0.2546},{0.825,0.2706},{0.85,0.2901},{0.875,0.3136},
			{0.90,0.3415},{0.925,0.3734},{0.95,0.4084},{0.975,0.4448},{1.00,0.4805},{1.025,0.5136},{1.05,0.5427},
			{1.075,0.5677},{1.10,0.5883},{1.125,0.6053},{1.15,0.6191},{1.20,0.6393},{1.25,0.6518},{1.30,0.6589},
			{1.35,0.6621},{1.40,0.6625},{1.45,0.6607},{1.50,0.6573},{1.55,0.6528},{1.60,0.6474},{1.65,0.6413},
			{1.70,0.6347},{1.75,0.6280},{1.80,0.6210},{1.85,0.6141},{1.90,0.6072},{1.95,0.6003},{2.00,0.5934},
			{2.05,0.5867},{2.10,0.5804},{2.15,0.5743},{2.20,0.5685},{2.25,0.5630},{2.30,0.5577},{2.35,0.5527},
			{2.40,0.5481},{2.45,0.5438},{2.50,0.5397},{2.60,0.5325},{2.70,0.5264},{2.80,0.5211},{2.90,0.5168},
			{3.00,0.5133},{3.10,0.5105},{3.20,0.5084},{3.30,0.5067},{3.40,0.5054},{3.50,0.5040},{3.60,0.5030},
			{3.70,0.5022},{3.80,0.5016},{3.90,0.5010},{4.00,0.5006},{4.20,0.4998},{4.40,0.4995},{4.60,0.4992},
			{4.80,0.4990},{5.00,0.4988}
		};
		OutCount = sizeof(T) / sizeof(T[0]);
		return T;
	}

	inline const FDragPoint* G7Table(std::size_t& OutCount)
	{
		static const FDragPoint T[] = {
			{0.00,0.1198},{0.05,0.1197},{0.10,0.1196},{0.15,0.1194},{0.20,0.1193},{0.25,0.1194},{0.30,0.1194},
			{0.35,0.1194},{0.40,0.1193},{0.45,0.1193},{0.50,0.1194},{0.55,0.1193},{0.60,0.1194},{0.65,0.1197},
			{0.70,0.1202},{0.725,0.1207},{0.75,0.1215},{0.775,0.1226},{0.80,0.1242},{0.825,0.1266},{0.85,0.1306},
			{0.875,0.1368},{0.90,0.1464},{0.925,0.1660},{0.95,0.2054},{0.975,0.2993},{1.00,0.3803},{1.025,0.4015},
			{1.05,0.4043},{1.075,0.4034},{1.10,0.4014},{1.125,0.3987},{1.15,0.3955},{1.20,0.3884},{1.25,0.3810},
			{1.30,0.3732},{1.35,0.3657},{1.40,0.3580},{1.50,0.3440},{1.55,0.3376},{1.60,0.3315},{1.65,0.3260},
			{1.70,0.3209},{1.75,0.3160},{1.80,0.3117},{1.85,0.3078},{1.90,0.3042},{1.95,0.3010},{2.00,0.2980},
			{2.05,0.2951},{2.10,0.2922},{2.15,0.2892},{2.20,0.2864},{2.25,0.2835},{2.30,0.2807},{2.35,0.2779},
			{2.40,0.2752},{2.45,0.2725},{2.50,0.2697},{2.55,0.2670},{2.60,0.2643},{2.65,0.2615},{2.70,0.2588},
			{2.75,0.2561},{2.80,0.2533},{2.85,0.2506},{2.90,0.2479},{2.95,0.2451},{3.00,0.2424},{3.10,0.2368},
			{3.20,0.2313},{3.30,0.2258},{3.40,0.2205},{3.50,0.2154},{3.60,0.2106},{3.70,0.2060},{3.80,0.2017},
			{3.90,0.1975},{4.00,0.1935},{4.20,0.1861},{4.40,0.1793},{4.60,0.1730},{4.80,0.1672},{5.00,0.1618}
		};
		OutCount = sizeof(T) / sizeof(T[0]);
		return T;
	}

	/** Drag coefficient of the reference projectile at this Mach number (linear between table points). */
	inline double DragCd(EDragModel Model, double Mach)
	{
		std::size_t N = 0;
		const FDragPoint* T = (Model == EDragModel::G7) ? G7Table(N) : G1Table(N);
		if (Mach <= T[0].Mach) { return T[0].Cd; }
		if (Mach >= T[N - 1].Mach) { return T[N - 1].Cd; }
		// Tables are short and ordered: a binary search keeps this cheap at 240 steps per bullet per second.
		std::size_t Lo = 0, Hi = N - 1;
		while (Hi - Lo > 1)
		{
			const std::size_t Mid = (Lo + Hi) / 2;
			if (T[Mid].Mach <= Mach) { Lo = Mid; } else { Hi = Mid; }
		}
		const double A = (Mach - T[Lo].Mach) / (T[Hi].Mach - T[Lo].Mach);
		return T[Lo].Cd + (T[Hi].Cd - T[Lo].Cd) * A;
	}

	// ------------------------------------------------------------------
	// Air
	// ------------------------------------------------------------------

	/** Station pressure (Pa) at an altitude above sea level, standard atmosphere. */
	inline double PressureAtAltitude(double AltitudeM, double SeaLevelPa = 101325.0)
	{
		return SeaLevelPa * std::pow(1.0 - 2.25577e-5 * AltitudeM, 5.25588);
	}

	/** Saturation vapour pressure of water (Pa) at a temperature (Tetens). */
	inline double SaturationVapourPressure(double TempC)
	{
		return 610.78 * std::exp(17.27 * TempC / (TempC + 237.3));
	}

	/** Density of moist air (kg/m^3). Humid air is lighter than dry air. */
	inline double AirDensity(double TempC, double PressurePa, double HumidityPct)
	{
		const double Tk = TempC + 273.15;
		const double Pv = SaturationVapourPressure(TempC) * std::fmax(0.0, std::fmin(HumidityPct, 100.0)) / 100.0;
		const double Pd = PressurePa - Pv;
		return Pd / (287.058 * Tk) + Pv / (461.495 * Tk);
	}

	/** Speed of sound (m/s) in air at a temperature, with the small humidity correction. */
	inline double SpeedOfSound(double TempC, double HumidityPct = 0.0)
	{
		// Water vapour is lighter than air, so humid air carries sound a little faster
		// (about 0.6 m/s more at 20 C and 100%, more when warm).
		const double Dry = 331.3 * std::sqrt(1.0 + TempC / 273.15);
		const double VapourFraction = SaturationVapourPressure(TempC) * std::fmax(0.0, std::fmin(HumidityPct, 100.0)) / 100.0 / 101325.0;
		return Dry * (1.0 + 0.14 * VapourFraction);
	}

	// ------------------------------------------------------------------
	// Spin: stability, spin drift, aerodynamic jump
	// ------------------------------------------------------------------

	/**
	 * Miller's gyroscopic stability factor. Above about 1.4 the bullet flies point first;
	 * 1.0-1.4 is marginal (it wobbles and loses some BC); below 1.0 it tumbles (keyholes).
	 */
	inline double MillerStability(double MassGrains, double DiameterIn, double LengthIn, double TwistIn,
		double VelocityFps, double TempC, double PressurePa)
	{
		if (TwistIn <= 0.0 || DiameterIn <= 0.0) { return 0.0; }
		const double TwistCal = TwistIn / DiameterIn;
		const double LengthCal = LengthIn / DiameterIn;
		const double Sg = 30.0 * MassGrains / (TwistCal * TwistCal * DiameterIn * DiameterIn * DiameterIn * LengthCal * (1.0 + LengthCal * LengthCal));
		const double VelFactor = std::cbrt(std::fmax(VelocityFps, 100.0) / 2800.0);
		const double TempF = TempC * 9.0 / 5.0 + 32.0;
		const double PressInHg = PressurePa / 3386.389;
		const double AirFactor = ((TempF + 460.0) / 519.0) * (29.92 / PressInHg);
		return Sg * VelFactor * AirFactor;
	}

	/** Spin drift (m) after a time of flight, Litz's fit: 1.25 (Sg + 1.2) t^1.83 inches. */
	inline double SpinDriftMetres(double Sg, double TimeOfFlight)
	{
		if (Sg <= 0.0 || TimeOfFlight <= 0.0) { return 0.0; }
		// The fit comes from rifle bullets (Sg about 1.3-3). Short pistol bullets have huge Sg values from
		// Miller's rule but drift very little, so the stability used here is capped.
		const double S = std::fmin(Sg, 3.0);
		return 1.25 * (S + 1.2) * std::pow(TimeOfFlight, 1.83) * MetresPerInch;
	}

	/**
	 * Aerodynamic jump in MOA per mph of crosswind (Litz). With a right-hand twist,
	 * a wind from the left throws the bullet up, a wind from the right throws it down.
	 */
	inline double AeroJumpMoaPerMph(double Sg, double LengthCal)
	{
		return std::fmax(0.0, 0.01 * Sg - 0.0024 * LengthCal + 0.032);
	}

	// ------------------------------------------------------------------
	// Flight
	// ------------------------------------------------------------------

	struct FFlight
	{
		EDragModel Model = EDragModel::G1;
		double BcKgM2 = 0.15 * KgM2PerLbIn2; // ballistic coefficient in kg/m^2
		double AirDensity = 1.225;
		double SoundSpeed = 340.3;
		double DragScale = 1.0;               // > 1 while wobbling or tumbling
		Vec3 Gravity { 0.0, 0.0, -9.80665 };
		Vec3 EarthSpin;                        // Earth's rotation vector in the same frame (rad/s); zero to ignore
	};

	/** Acceleration (m/s^2) of a bullet moving at Velocity through air moving at Wind. */
	inline Vec3 Acceleration(const FFlight& F, const Vec3& Velocity, const Vec3& Wind)
	{
		const Vec3 Rel = Velocity - Wind;
		const double V = Rel.Length();
		const double Cd = DragCd(F.Model, V / F.SoundSpeed);
		// a = rho v^2 Cd pi / (8 BC), with BC in kg/m^2 (BC = sectional density / form factor).
		const double K = F.AirDensity * Cd * Pi / (8.0 * F.BcKgM2) * F.DragScale;
		Vec3 A = Rel * (-K * V);
		A += F.Gravity;
		A += F.EarthSpin.Cross(Velocity) * -2.0; // Coriolis
		return A;
	}

	/** One second-order Runge-Kutta (Heun) step. */
	inline void Step(const FFlight& F, Vec3& Position, Vec3& Velocity, const Vec3& Wind, double Dt)
	{
		const Vec3 A1 = Acceleration(F, Velocity, Wind);
		const Vec3 V1 = Velocity + A1 * Dt;
		const Vec3 A2 = Acceleration(F, V1, Wind);
		Position += (Velocity + V1) * (0.5 * Dt);
		Velocity += (A1 + A2) * (0.5 * Dt);
	}

	/** Result of flying a bullet in a flat frame: X downrange, Y right, Z up. */
	struct FTrajectoryPoint
	{
		double Range = 0.0;    // m downrange
		double Height = 0.0;   // m above the bore line extended (negative = below)
		double Drift = 0.0;    // m right of the bore line (wind + spin)
		double Speed = 0.0;    // m/s
		double Time = 0.0;     // s
	};

	/**
	 * Flies a bullet in a simple frame (X downrange, Y right, Z up) from the origin at the given
	 * launch elevation and returns where it is when it reaches Range. Wind is constant (m/s, world frame).
	 * Spin drift is added from Sg and the time of flight (positive Sg drifts right, negative left).
	 */
	inline FTrajectoryPoint FlyTo(const FFlight& F, double MuzzleVelocity, double ElevationRad, double Range,
		const Vec3& Wind, double SpinSg = 0.0, double Dt = 1.0 / 2000.0)
	{
		Vec3 P;
		Vec3 V(MuzzleVelocity * std::cos(ElevationRad), 0.0, MuzzleVelocity * std::sin(ElevationRad));
		double T = 0.0;
		FTrajectoryPoint Out;
		while (P.X < Range && T < 10.0)
		{
			const Vec3 PrevP = P, PrevV = V;
			Step(F, P, V, Wind, Dt);
			T += Dt;
			if (P.X >= Range)
			{
				const double A = (Range - PrevP.X) / (P.X - PrevP.X);
				const Vec3 Pi_ = PrevP + (P - PrevP) * A;
				const Vec3 Vi = PrevV + (V - PrevV) * A;
				Out.Range = Range;
				Out.Height = Pi_.Z;
				Out.Time = T - Dt + Dt * A;
				Out.Speed = Vi.Length();
				const double Spin = SpinDriftMetres(std::fabs(SpinSg), Out.Time) * (SpinSg >= 0.0 ? 1.0 : -1.0);
				Out.Drift = Pi_.Y + Spin;
				return Out;
			}
			if (V.X <= 1.0) { break; }
		}
		Out.Range = P.X; Out.Height = P.Z; Out.Drift = P.Y; Out.Speed = V.Length(); Out.Time = T;
		return Out;
	}

	/**
	 * Launch elevation (radians above the bore-to-target line) at which the bullet crosses the
	 * sight line again at ZeroRange. The sight line sits SightHeight above the bore.
	 */
	inline double SolveZeroElevation(const FFlight& F, double MuzzleVelocity, double SightHeight, double ZeroRange)
	{
		// Height of the bullet relative to the sight line at the zero range, as a function of elevation:
		// monotonic, so a secant/bisection search converges in a handful of flights.
		double Lo = -0.01, Hi = 0.20;
		auto Miss = [&](double Elev) { return FlyTo(F, MuzzleVelocity, Elev, ZeroRange, Vec3()).Height - SightHeight; };
		double MLo = Miss(Lo), MHi = Miss(Hi);
		if (MLo > 0.0 || MHi < 0.0) { return std::atan2(SightHeight, ZeroRange); }
		for (int i = 0; i < 40; ++i)
		{
			const double Mid = 0.5 * (Lo + Hi);
			const double M = Miss(Mid);
			if (std::fabs(M) < 1e-5) { return Mid; }
			if (M < 0.0) { Lo = Mid; MLo = M; } else { Hi = Mid; MHi = M; }
		}
		return 0.5 * (Lo + Hi);
	}

	// ------------------------------------------------------------------
	// Terminal: going through things
	// ------------------------------------------------------------------

	/**
	 * Poncelet penetration: the resisting force is Area * (Strength + Coef * Density * v^2).
	 * Returns the depth (m) at which the bullet stops.
	 */
	inline double PenetrationDepth(double MassKg, double AreaM2, double Speed, double Strength, double Density, double Coef)
	{
		const double B = Coef * Density;
		if (B <= 0.0) { return Strength > 0.0 ? MassKg * Speed * Speed / (2.0 * AreaM2 * Strength) : 1e9; }
		return MassKg / (2.0 * B * AreaM2) * std::log(1.0 + B * Speed * Speed / Strength);
	}

	/** Speed (m/s) left after pushing through Thickness metres of the material (0 if it stops). */
	inline double SpeedAfterPenetration(double MassKg, double AreaM2, double Speed, double Strength, double Density, double Coef, double Thickness)
	{
		const double B = Coef * Density;
		if (B <= 0.0)
		{
			const double V2 = Speed * Speed - 2.0 * AreaM2 * Strength * Thickness / MassKg;
			return V2 > 0.0 ? std::sqrt(V2) : 0.0;
		}
		const double S = Strength / B;
		const double V2 = (S + Speed * Speed) * std::exp(-2.0 * B * AreaM2 * Thickness / MassKg) - S;
		return V2 > 0.0 ? std::sqrt(V2) : 0.0;
	}
}
