#pragma once

#include <stdint.h>
#include <iostream>

struct MemorySize
{
    static const int32_t min = 0, max = 0x7FFFFFFF;
    int32_t size;

    friend std::istream& operator>>(std::istream& in, MemorySize& out)
    {
        double tmp;
        if(!(in >> tmp))
            return in;
        if (!in.eof())
        {
            char c;
            in >> std::ws >> c;
            if (!in.eof())
            {
                if (c == 'K' || c == 'k')
                    tmp *= 1024;
                else if (c == 'M' || c == 'm')
                    tmp *= 1024 * 1024;
                else if (c == 'G' || c == 'g')
                    tmp *= 1024 * 1024 * 1024;
                else
                    tmp = -1;
            }
        }
        if (tmp >= (double)min && tmp <= (double)max)
        {
            out.size = static_cast<int32_t>(tmp + 0.5);
        }
        else
            in.setstate(std::ios::failbit);

        return in;
    }
};

struct Ratio
{
    int numer, denom = 1;

    friend std::istream& operator>>(std::istream& in, Ratio& out)
    {
        if(!(in >> out.numer) || in.eof())
            return in;
        char c;
        if (!(in >> c) || c != '/')
        {
            in.unget();
            return in;
        }

        in >> out.denom;
        return in;
    }
};

struct Size2D
{
    unsigned width, height;

    friend std::istream& operator>>(std::istream& in, Size2D& out)
    {
        if(!(in >> out.width))
            return in;
        char c;
        if(!(in >> c) || c != 'x')
            in.setstate(std::ios::failbit);
        else
            in >> out.height;
        return in;
    }
};

struct VersionNumber
{
    unsigned major = 0, minor = 0, patch = 0;

    friend std::istream& operator>>(std::istream& in, VersionNumber& out)
    {
        out = {};
        if(!(in >> out.major) || in.eof())
            return in;
        char c;
        if (!(in >> c) || c != '.')
        {
            in.unget();
            return in;
        }
        if(!(in >> out.minor) || in.eof())
            return in;
        if (!(in >> c) || c != '.')
        {
            in.unget();
            return in;
        }
        in >> out.patch;
        return in;
    }
};
