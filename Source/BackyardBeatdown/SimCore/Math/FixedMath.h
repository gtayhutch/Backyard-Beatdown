#pragma once

#include "CoreTypes.h"
#include "Math/MathFwd.h"

#include <compare>
#include <limits>

struct BACKYARDBEATDOWN_API FFixed32
{
    static constexpr int32 Scale = 1000;

    static constexpr FFixed32 FromRaw(int32 Raw) { return FFixed32(Raw); }
    static constexpr FFixed32 FromInt(int32 Value) { return FromWideRaw(int64{Value} * Scale); }
    static FFixed32 FromFloat(float Value);

    constexpr FFixed32() = default;
    constexpr int32 GetRawValue() const { return RawValue; }
    float ToFloat() const;

    constexpr auto operator<=>(const FFixed32&) const = default;
    constexpr FFixed32 operator+(FFixed32 Other) const { return FromWideRaw(int64{RawValue} + Other.RawValue); }
    constexpr FFixed32 operator-(FFixed32 Other) const { return FromWideRaw(int64{RawValue} - Other.RawValue); }
    constexpr FFixed32 operator-() const { return FromWideRaw(-int64{RawValue}); }
    constexpr FFixed32 operator*(FFixed32 Other) const { return FromWideRaw(int64{RawValue} * Other.RawValue / Scale); }
    constexpr FFixed32 operator/(FFixed32 Other) const
    {
        return Other.RawValue == 0 ? FFixed32{} : FromWideRaw(int64{RawValue} * Scale / Other.RawValue);
    }
    constexpr FFixed32& operator+=(FFixed32 Other) { return *this = *this + Other; }
    constexpr FFixed32& operator-=(FFixed32 Other) { return *this = *this - Other; }
    constexpr FFixed32& operator*=(FFixed32 Other) { return *this = *this * Other; }
    constexpr FFixed32& operator/=(FFixed32 Other) { return *this = *this / Other; }

    static constexpr FFixed32 Abs(FFixed32 Value) { return Value.RawValue < 0 ? -Value : Value; }
    static constexpr FFixed32 Min(FFixed32 A, FFixed32 B) { return A < B ? A : B; }
    static constexpr FFixed32 Max(FFixed32 A, FFixed32 B) { return A > B ? A : B; }
    static constexpr FFixed32 Clamp(FFixed32 Value, FFixed32 Low, FFixed32 High) { return Min(Max(Value, Low), High); }
    static constexpr FFixed32 Sign(FFixed32 Value) { return FromInt((Value.RawValue > 0) - (Value.RawValue < 0)); }
    static constexpr FFixed32 Lerp(FFixed32 A, FFixed32 B, FFixed32 AlphaFixed)
    {
        return FromWideRaw(A.RawValue + (int64{B.RawValue} - A.RawValue) * AlphaFixed.RawValue / Scale);
    }
    static FFixed32 Sqrt(FFixed32 Value);

private:
    friend struct FFixedVec2;
    friend struct FFixedVec3;

    explicit constexpr FFixed32(int32 Raw) : RawValue(Raw) {}
    static constexpr FFixed32 FromWideRaw(int64 Raw)
    {
        constexpr int32 Low = std::numeric_limits<int32>::min();
        constexpr int32 High = std::numeric_limits<int32>::max();
        return FromRaw(Raw < Low ? Low : Raw > High ? High : static_cast<int32>(Raw));
    }

    int32 RawValue = 0;
};

inline constexpr int32 kFixedScale = FFixed32::Scale;

struct BACKYARDBEATDOWN_API FFixedVec2
{
    FFixed32 X;
    FFixed32 Y;

    bool operator==(const FFixedVec2&) const = default;
    FFixedVec2 operator+(const FFixedVec2& Other) const { return {X + Other.X, Y + Other.Y}; }
    FFixedVec2 operator-(const FFixedVec2& Other) const { return {X - Other.X, Y - Other.Y}; }
    FFixedVec2 operator-() const { return {-X, -Y}; }
    FFixedVec2 operator*(FFixed32 Scale) const { return {X * Scale, Y * Scale}; }
    FFixed32 Dot(const FFixedVec2& Other) const;
    FFixed32 Cross2D(const FFixedVec2& Other) const;
    int64 LengthSquared64() const;
    FFixed32 Length() const;
    FFixedVec2 GetNormalizedSafe() const;
    FFixedVec2 RotateByDegrees(FFixed32 Degrees) const;
};

struct BACKYARDBEATDOWN_API FFixedVec3
{
    FFixed32 X;
    FFixed32 Y;
    FFixed32 Z;

    bool operator==(const FFixedVec3&) const = default;
    FFixedVec2 GetXY() const { return {X, Y}; }
    void SetXY(const FFixedVec2& XY) { X = XY.X; Y = XY.Y; }
    FFixed32 Dot(const FFixedVec3& Other) const;
    FFixedVec3 Cross(const FFixedVec3& Other) const;
    int64 LengthSquared64() const;
    FFixed32 Length() const;
    FFixedVec3 GetNormalizedSafe() const;
    FVector ToFVector() const;
    static FFixedVec3 FromFVector(const FVector& Value);
};

struct BACKYARDBEATDOWN_API FFixedTrig
{
    static FFixed32 NormalizeAngle360(FFixed32 Degrees);
    static FFixed32 NormalizeAngle180(FFixed32 Degrees);
    static FFixed32 Sin(FFixed32 Degrees);
    static FFixed32 Cos(FFixed32 Degrees);
    static FFixed32 Atan2(FFixed32 Y, FFixed32 X);
};

struct BACKYARDBEATDOWN_API FSimRng
{
    explicit constexpr FSimRng(uint32 Seed = 0x12345678u) : State(Seed == 0 ? 0x12345678u : Seed) {}
    uint32 Next();

private:
    uint32 State;
};
