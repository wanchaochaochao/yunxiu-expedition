#pragma once

#include <algorithm>
#include <cmath>

namespace character::math {

struct Vec {
    double x = 0, y = 0, z = 0;
    Vec operator+(Vec b) const { return {x+b.x, y+b.y, z+b.z}; }
    Vec operator-(Vec b) const { return {x-b.x, y-b.y, z-b.z}; }
    Vec operator*(double s) const { return {x*s, y*s, z*s}; }
    double dot(Vec b) const { return x*b.x + y*b.y + z*b.z; }
    Vec cross(Vec b) const { return {y*b.z-z*b.y, z*b.x-x*b.z, x*b.y-y*b.x}; }
    double length2() const { return dot(*this); }
    double length() const { return std::sqrt(length2()); }
    Vec unit() const {
        const double n = length();
        return n > 0 ? *this * (1/n) : Vec{};
    }
    Vec limited(double maximum) const {
        const double n = length();
        return n > maximum ? *this * (maximum/n) : *this;
    }
    Vec lerp(Vec b, double t) const { return *this + (b-*this)*t; }
    static Vec load(const double* p) { return {p[0], p[1], p[2]}; }
    void store(double* p) const { p[0]=x; p[1]=y; p[2]=z; }
};

struct Quat {
    double x = 0, y = 0, z = 0, w = 1;

    static Quat load(const double* p) { return {p[0], p[1], p[2], p[3]}; }
    void store(double* p) const { p[0]=x; p[1]=y; p[2]=z; p[3]=w; }
    Quat inverse() const { return {-x, -y, -z, w}; }
    Quat operator*(Quat b) const {
        return {x*b.w + w*b.x + y*b.z - z*b.y, y*b.w + w*b.y + z*b.x - x*b.z,
                z*b.w + w*b.z + x*b.y - y*b.x, w*b.w - x*b.x - y*b.y - z*b.z};
    }
    Vec rotate(Vec v) const {
        const Vec xyz{x,y,z}, t = xyz.cross(v)*2;
        return v + t*w + xyz.cross(t);
    }
    Quat unit() const {
        const double n = std::sqrt(x*x+y*y+z*z+w*w);
        return n > 0 ? Quat{x/n,y/n,z/n,w/n} : Quat{};
    }
    static Quat axis(Vec v, double radians) {
        const double s = std::sin(0.5*radians);
        return {v.x*s, v.y*s, v.z*s, std::cos(0.5*radians)};
    }
    static Quat fromUnitVectors(Vec a, Vec b) {
        const double d = a.dot(b)+1;
        if (d < 1e-8) {
            const Vec ortho = std::abs(a.x) > std::abs(a.z) ? Vec{-a.y,a.x,0} : Vec{0,-a.z,a.y};
            return Quat{ortho.x,ortho.y,ortho.z,0}.unit();
        }
        const Vec c = a.cross(b);
        return Quat{c.x,c.y,c.z,d}.unit();
    }
    Quat slerp(Quat b, double t) const {
        double d = x*b.x + y*b.y + z*b.z + w*b.w;
        if (d < 0) {
            b = {-b.x,-b.y,-b.z,-b.w};
            d = -d;
        }
        double s = 1-t;
        if (d < 0.9995) {
            const double angle = std::acos(d), denom = std::sin(angle);
            s = std::sin(s*angle)/denom;
            t = std::sin(t*angle)/denom;
        }
        const Quat q{x*s+b.x*t,y*s+b.y*t,z*s+b.z*t,w*s+b.w*t};
        return d < 0.9995 ? q : q.unit();
    }
};

// Column vectors retain the centimetre conversion and the small non-uniform
// scales in the exported joints throughout forward kinematics.
struct Affine {
    Vec x{1,0,0}, y{0,1,0}, z{0,0,1}, p{};

    static Affine local(Vec p, Quat q, Vec scale = {1,1,1}) {
        return {q.rotate({1,0,0})*scale.x, q.rotate({0,1,0})*scale.y, q.rotate({0,0,1})*scale.z, p};
    }
    Vec direction(Vec v) const { return x*v.x + y*v.y + z*v.z; }
    Vec point(Vec v) const { return direction(v) + p; }
    Affine operator*(const Affine& b) const {
        return {direction(b.x), direction(b.y), direction(b.z), point(b.p)};
    }
    double determinant() const { return x.dot(y.cross(z)); }
    Vec inverseDirection(Vec v) const {
        return Vec{v.dot(y.cross(z)),v.dot(z.cross(x)),v.dot(x.cross(y))}*(1/determinant());
    }
    Quat rotation() const {
        const Vec a=x.unit(), b=y.unit(), c=z.unit();
        const double trace=a.x+b.y+c.z;
        if (trace > 0) {
            const double f=0.5/std::sqrt(trace+1);
            return {(b.z-c.y)*f,(c.x-a.z)*f,(a.y-b.x)*f,0.25/f};
        }
        if (a.x > b.y && a.x > c.z) {
            const double f=2*std::sqrt(1+a.x-b.y-c.z);
            return {0.25*f,(b.x+a.y)/f,(c.x+a.z)/f,(b.z-c.y)/f};
        }
        if (b.y > c.z) {
            const double f=2*std::sqrt(1+b.y-a.x-c.z);
            return {(b.x+a.y)/f,0.25*f,(c.y+b.z)/f,(c.x-a.z)/f};
        }
        const double f=2*std::sqrt(1+c.z-a.x-b.y);
        return {(c.x+a.z)/f,(c.y+b.z)/f,0.25*f,(a.y-b.x)/f};
    }
};

} // namespace character::math
