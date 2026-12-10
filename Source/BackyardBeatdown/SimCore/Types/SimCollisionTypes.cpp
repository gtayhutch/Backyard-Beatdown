#include "SimCollisionTypes.h"

namespace
{
    constexpr int64 ParameterScale = 1 << 20;

    struct FRawVector
    {
        int64 X, Y, Z;

        explicit FRawVector(const FFixedVec3& A, const FFixedVec3& B)
            : X(int64{A.X.GetRawValue()} - B.X.GetRawValue()),
              Y(int64{A.Y.GetRawValue()} - B.Y.GetRawValue()),
              Z(int64{A.Z.GetRawValue()} - B.Z.GetRawValue())
        {}

        int64 Dot(const FRawVector& Other) const { return X * Other.X + Y * Other.Y + Z * Other.Z; }
        void DivideByFour() { X /= 4; Y /= 4; Z /= 4; }
    };

    int64 UnitParameter(int64 Numerator, int64 Denominator)
    {
        if (Numerator <= 0 || Denominator <= 0)
        {
            return 0;
        }
        if (Numerator >= Denominator)
        {
            return ParameterScale;
        }
        // Binary long division avoids overflowing when the Gram determinant is large.
        int64 Value = 0;
        for (int64 Bit = ParameterScale >> 1; Bit != 0; Bit >>= 1)
        {
            Numerator *= 2;
            if (Numerator >= Denominator)
            {
                Numerator -= Denominator;
                Value |= Bit;
            }
        }
        return Value;
    }

    FFixed32 PointAt(FFixed32 Start, FFixed32 End, int64 T)
    {
        const int64 Delta = int64{End.GetRawValue()} - Start.GetRawValue();
        return FFixed32::FromRaw(static_cast<int32>(Start.GetRawValue() + Delta * T / ParameterScale));
    }
}

bool IntersectCapsuleCapsule(const FSimCapsule& A, const FSimCapsule& B, FFixedVec3& OutContactPoint)
{
    if (A.Radius < FFixed32{} || B.Radius < FFixed32{})
    {
        return false;
    }
    FRawVector D1(A.End, A.Start);
    FRawVector D2(B.End, B.Start);
    FRawVector R(A.Start, B.Start);
    // Raw positions are int32. Scaling extreme deltas before the dot products bounds all intermediates.
    const auto IsLarge = [](const FRawVector& V)
    {
        constexpr int64 Limit = 1 << 29;
        return V.X >= Limit || V.X <= -Limit || V.Y >= Limit || V.Y <= -Limit || V.Z >= Limit || V.Z <= -Limit;
    };
    while (IsLarge(D1) || IsLarge(D2) || IsLarge(R))
    {
        D1.DivideByFour();
        D2.DivideByFour();
        R.DivideByFour();
    }
    int64 Aa = D1.Dot(D1), Ee = D2.Dot(D2), Bb = D1.Dot(D2), Cc = D1.Dot(R), Ff = D2.Dot(R);
    constexpr int64 DotLimit = 1 << 29;
    while (Aa >= DotLimit || Ee >= DotLimit || Cc >= DotLimit || Cc <= -DotLimit || Ff >= DotLimit || Ff <= -DotLimit)
    {
        Aa /= 2; Ee /= 2; Bb /= 2; Cc /= 2; Ff /= 2;
    }

    int64 S = 0;
    int64 T = 0;
    if (Aa == 0)
    {
        T = UnitParameter(Ff, Ee);
    }
    else if (Ee == 0)
    {
        S = UnitParameter(-Cc, Aa);
    }
    else
    {
        const int64 Denominator = Aa * Ee - Bb * Bb;
        S = UnitParameter(Bb * Ff - Cc * Ee, Denominator);
        const int64 TNumerator = Bb * S + Ff * ParameterScale;
        if (TNumerator <= 0)
        {
            S = UnitParameter(-Cc, Aa);
        }
        else if (TNumerator >= Ee * ParameterScale)
        {
            T = ParameterScale;
            S = UnitParameter(Bb - Cc, Aa);
        }
        else
        {
            T = TNumerator / Ee;
        }
    }

    const FFixedVec3 P{PointAt(A.Start.X, A.End.X, S), PointAt(A.Start.Y, A.End.Y, S), PointAt(A.Start.Z, A.End.Z, S)};
    const FFixedVec3 Q{PointAt(B.Start.X, B.End.X, T), PointAt(B.Start.Y, B.End.Y, T), PointAt(B.Start.Z, B.End.Z, T)};
    const int64 Radius = int64{A.Radius.GetRawValue()} + B.Radius.GetRawValue();
    const FRawVector D(P, Q);
    const uint64 ReachSquared = uint64{static_cast<uint64>(Radius)} * Radius;
    uint64 Remaining = ReachSquared;
    for (const int64 Axis : {D.X, D.Y, D.Z})
    {
        const uint64 Magnitude = static_cast<uint64>(Axis < 0 ? -Axis : Axis);
        const uint64 Squared = Magnitude * Magnitude;
        if (Squared > Remaining)
        {
            return false;
        }
        Remaining -= Squared;
    }
    OutContactPoint = {PointAt(P.X, Q.X, ParameterScale / 2), PointAt(P.Y, Q.Y, ParameterScale / 2),
        PointAt(P.Z, Q.Z, ParameterScale / 2)};
    return true;
}

bool IntersectCapsuleSphere(const FSimCapsule& Capsule, const FSimSphere& Sphere, FFixedVec3& OutContactPoint)
{
    return IntersectCapsuleCapsule(Capsule, {Sphere.Center, Sphere.Center, Sphere.Radius}, OutContactPoint);
}
