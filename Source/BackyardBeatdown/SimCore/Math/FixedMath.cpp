#include "FixedMath.h"

#include "Math/Vector.h"

#include <cmath>

namespace
{
    constexpr int32 FullTurn = 360 * kFixedScale;
    constexpr int32 HalfTurn = 180 * kFixedScale;
    constexpr int32 QuarterTurn = 90 * kFixedScale;
    constexpr int64 TangentScale = 1'000'000;

    // Integer samples at one-degree intervals, inclusive of both endpoints.
    constexpr int32 SineQuarter[] = {
        0, 17, 35, 52, 70, 87, 105, 122, 139, 156, 174, 191,
        208, 225, 242, 259, 276, 292, 309, 326, 342, 358, 375, 391,
        407, 423, 438, 454, 469, 485, 500, 515, 530, 545, 559, 574,
        588, 602, 616, 629, 643, 656, 669, 682, 695, 707, 719, 731,
        743, 755, 766, 777, 788, 799, 809, 819, 829, 839, 848, 857,
        866, 875, 883, 891, 899, 906, 914, 921, 927, 934, 940, 946,
        951, 956, 961, 966, 970, 974, 978, 982, 985, 988, 990, 993,
        995, 996, 998, 999, 999, 1000, 1000,
    };
    constexpr int32 TangentOctant[] = {
        0, 17455, 34921, 52408, 69927, 87489, 105104, 122785, 140541,
        158384, 176327, 194380, 212557, 230868, 249328, 267949, 286745, 305731,
        324920, 344328, 363970, 383864, 404026, 424475, 445229, 466308, 487733,
        509525, 531709, 554309, 577350, 600861, 624869, 649408, 674509, 700208,
        726543, 753554, 781286, 809784, 839100, 869287, 900404, 932515, 965689,
        1000000,
    };

    uint64 IntegerSqrt(uint64 Value)
    {
        uint64 Root = 0;
        for (uint64 Bit = uint64{1} << 62; Bit != 0; Bit >>= 2)
        {
            if (Value >= Root + Bit)
            {
                Value -= Root + Bit;
                Root = (Root >> 1) + Bit;
            }
            else
            {
                Root >>= 1;
            }
        }
        return Root;
    }

    FFixed32 FromWorldUnits(double Value)
    {
        if (std::isnan(Value))
        {
            return {};
        }
        constexpr int32 Low = std::numeric_limits<int32>::min();
        constexpr int32 High = std::numeric_limits<int32>::max();
        const double Scaled = Value * kFixedScale;
        return FFixed32::FromRaw(Scaled < Low ? Low : Scaled > High ? High : static_cast<int32>(Scaled));
    }

    int64 Product(FFixed32 A, FFixed32 B)
    {
        return int64{A.GetRawValue()} * B.GetRawValue();
    }

    uint64 RawLengthSquared(FFixed32 X, FFixed32 Y, FFixed32 Z = {})
    {
        return static_cast<uint64>(Product(X, X)) + static_cast<uint64>(Product(Y, Y)) +
            static_cast<uint64>(Product(Z, Z));
    }

    int64 ToLengthSquared64(uint64 RawSquared)
    {
        constexpr int64 Max = std::numeric_limits<int64>::max();
        return RawSquared > static_cast<uint64>(Max) ? Max : static_cast<int64>(RawSquared);
    }

    // Up to three products fit in unsigned 64 bits even when their signed sum would overflow.
    int64 ScaledSum(int64 A, int64 B, int64 C = 0)
    {
        uint64 Positive = 0;
        uint64 Negative = 0;
        const int64 Terms[] = {A, B, C};
        for (const int64 Term : Terms)
        {
            if (Term < 0)
            {
                Negative += static_cast<uint64>(-Term);
            }
            else
            {
                Positive += static_cast<uint64>(Term);
            }
        }
        return Positive >= Negative
            ? static_cast<int64>((Positive - Negative) / kFixedScale)
            : -static_cast<int64>((Negative - Positive) / kFixedScale);
    }

    int64 RawLengthForNormalization(uint64 RawSquared, int64& Precision)
    {
        constexpr uint64 PrecisionSquared = uint64{kFixedScale} * kFixedScale;
        // Preserve fractional length for tiny vectors when the scaled square still fits.
        Precision = RawSquared <= std::numeric_limits<uint64>::max() / PrecisionSquared ? kFixedScale : 1;
        return static_cast<int64>(IntegerSqrt(RawSquared * Precision * Precision));
    }

    FFixed32 NormalizeComponent(FFixed32 Component, int64 RawLength, int64 Precision)
    {
        return FFixed32::FromRaw(static_cast<int32>(int64{Component.GetRawValue()} * kFixedScale * Precision / RawLength));
    }

    int32 WrappedAngle(int32 Raw)
    {
        const int32 Remainder = Raw % FullTurn;
        return Remainder < 0 ? Remainder + FullTurn : Remainder;
    }

    int32 SinRaw(int32 Degrees)
    {
        const int32 Angle = WrappedAngle(Degrees);
        const int32 Half = Angle % HalfTurn;
        const int32 FirstQuarter = Half <= QuarterTurn ? Half : HalfTurn - Half;
        const int32 Sample = FirstQuarter / kFixedScale;
        int32 Magnitude = SineQuarter[Sample];
        if (Sample < 90)
        {
            Magnitude += (SineQuarter[Sample + 1] - Magnitude) * (FirstQuarter % kFixedScale) / kFixedScale;
        }
        return Angle < HalfTurn ? Magnitude : -Magnitude;
    }
}

FFixed32 FFixed32::FromFloat(float Value)
{
    return FromWorldUnits(Value);
}

float FFixed32::ToFloat() const
{
    return static_cast<float>(RawValue) / Scale;
}

FFixed32 FFixed32::Sqrt(FFixed32 Value)
{
    return Value.RawValue <= 0 ? FFixed32{} :
        FromWideRaw(static_cast<int64>(IntegerSqrt(static_cast<uint64>(Value.RawValue) * Scale)));
}

FFixed32 FFixedVec2::Dot(const FFixedVec2& Other) const
{
    return FFixed32::FromWideRaw(ScaledSum(Product(X, Other.X), Product(Y, Other.Y)));
}

FFixed32 FFixedVec2::Cross2D(const FFixedVec2& Other) const
{
    return FFixed32::FromWideRaw(ScaledSum(Product(X, Other.Y), -Product(Y, Other.X)));
}

int64 FFixedVec2::LengthSquared64() const
{
    return ToLengthSquared64(RawLengthSquared(X, Y));
}

FFixed32 FFixedVec2::Length() const
{
    return FFixed32::FromWideRaw(static_cast<int64>(IntegerSqrt(RawLengthSquared(X, Y))));
}

FFixedVec2 FFixedVec2::GetNormalizedSafe() const
{
    int64 Precision = 1;
    const int64 RawLength = RawLengthForNormalization(RawLengthSquared(X, Y), Precision);
    return RawLength < 1 ? FFixedVec2{} :
        FFixedVec2{NormalizeComponent(X, RawLength, Precision), NormalizeComponent(Y, RawLength, Precision)};
}

FFixedVec2 FFixedVec2::RotateByDegrees(FFixed32 Degrees) const
{
    const FFixed32 Cos = FFixedTrig::Cos(Degrees);
    const FFixed32 Sin = FFixedTrig::Sin(Degrees);
    return {FFixed32::FromWideRaw(ScaledSum(Product(X, Cos), -Product(Y, Sin))),
        FFixed32::FromWideRaw(ScaledSum(Product(X, Sin), Product(Y, Cos)))};
}

FFixed32 FFixedVec3::Dot(const FFixedVec3& Other) const
{
    return FFixed32::FromWideRaw(ScaledSum(Product(X, Other.X), Product(Y, Other.Y), Product(Z, Other.Z)));
}

FFixedVec3 FFixedVec3::Cross(const FFixedVec3& Other) const
{
    return {FFixed32::FromWideRaw(ScaledSum(Product(Y, Other.Z), -Product(Z, Other.Y))),
        FFixed32::FromWideRaw(ScaledSum(Product(Z, Other.X), -Product(X, Other.Z))),
        FFixed32::FromWideRaw(ScaledSum(Product(X, Other.Y), -Product(Y, Other.X)))};
}

int64 FFixedVec3::LengthSquared64() const
{
    return ToLengthSquared64(RawLengthSquared(X, Y, Z));
}

FFixed32 FFixedVec3::Length() const
{
    return FFixed32::FromWideRaw(static_cast<int64>(IntegerSqrt(RawLengthSquared(X, Y, Z))));
}

FFixedVec3 FFixedVec3::GetNormalizedSafe() const
{
    int64 Precision = 1;
    const int64 RawLength = RawLengthForNormalization(RawLengthSquared(X, Y, Z), Precision);
    return RawLength < 1 ? FFixedVec3{} :
        FFixedVec3{NormalizeComponent(X, RawLength, Precision), NormalizeComponent(Y, RawLength, Precision),
            NormalizeComponent(Z, RawLength, Precision)};
}

FVector FFixedVec3::ToFVector() const
{
    return FVector(static_cast<double>(X.GetRawValue()) / kFixedScale,
        static_cast<double>(Y.GetRawValue()) / kFixedScale,
        static_cast<double>(Z.GetRawValue()) / kFixedScale);
}

FFixedVec3 FFixedVec3::FromFVector(const FVector& Value)
{
    return {FromWorldUnits(Value.X), FromWorldUnits(Value.Y), FromWorldUnits(Value.Z)};
}

FFixed32 FFixedTrig::NormalizeAngle360(FFixed32 Degrees)
{
    return FFixed32::FromRaw(WrappedAngle(Degrees.GetRawValue()));
}

FFixed32 FFixedTrig::NormalizeAngle180(FFixed32 Degrees)
{
    const int32 Angle = WrappedAngle(Degrees.GetRawValue());
    return FFixed32::FromRaw(Angle >= HalfTurn ? Angle - FullTurn : Angle);
}

FFixed32 FFixedTrig::Sin(FFixed32 Degrees)
{
    return FFixed32::FromRaw(SinRaw(Degrees.GetRawValue()));
}

FFixed32 FFixedTrig::Cos(FFixed32 Degrees)
{
    return FFixed32::FromRaw(SinRaw(WrappedAngle(Degrees.GetRawValue()) + QuarterTurn));
}

FFixed32 FFixedTrig::Atan2(FFixed32 Y, FFixed32 X)
{
    const int64 XRaw = X.GetRawValue();
    const int64 YRaw = Y.GetRawValue();
    const int64 AbsX = XRaw < 0 ? -XRaw : XRaw;
    const int64 AbsY = YRaw < 0 ? -YRaw : YRaw;
    if (AbsX == 0 && AbsY == 0)
    {
        return {};
    }

    const bool bSteep = AbsY > AbsX;
    const int64 Ratio = bSteep ? AbsX * TangentScale / AbsY : AbsY * TangentScale / AbsX;
    int32 Lower = 0;
    int32 Upper = 45;
    while (Upper - Lower > 1)
    {
        const int32 Mid = (Lower + Upper) / 2;
        if (TangentOctant[Mid] <= Ratio)
        {
            Lower = Mid;
        }
        else
        {
            Upper = Mid;
        }
    }

    int32 Angle = Lower * kFixedScale + static_cast<int32>(
        (Ratio - TangentOctant[Lower]) * kFixedScale / (TangentOctant[Upper] - TangentOctant[Lower]));
    if (bSteep)
    {
        Angle = QuarterTurn - Angle;
    }
    if (XRaw < 0)
    {
        Angle = HalfTurn - Angle;
    }
    return NormalizeAngle180(FFixed32::FromRaw(YRaw < 0 ? -Angle : Angle));
}

uint32 FSimRng::Next()
{
    State ^= State << 13;
    State ^= State >> 17;
    State ^= State << 5;
    return State;
}
