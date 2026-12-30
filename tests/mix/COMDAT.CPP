// Inline functions, templates and their static data: COMDAT records, in
// both objects (PART 1 and 2); one copy of each is linked.
inline int twice(int x)
{
    static int calls;
    calls += 100;
    return calls + x * 2;
}

template<class T> struct Sum {
    static T total;
    static T add(T v);
};
template<class T> T Sum<T>::add(T v)
{
    total += v;
    return total;
}
template<class T> T Sum<T>::total = 5;

// their addresses, so that they are not only expanded inline
typedef int (*IntFn)(int);
typedef long (*LongFn)(long);

#if PART == 1
extern "C" int __cdecl part1(int x)
{
    IntFn volatile f = twice;
    return f(x);
}
extern "C" long __cdecl total1(long x)
{
    LongFn volatile f = Sum<long>::add;
    return f(x) + Sum<int>::add(1);
}
#else
extern "C" int __cdecl part2(int x)
{
    IntFn volatile f = twice;
    return f(x);
}
extern "C" long __cdecl total2(long x)
{
    LongFn volatile f = Sum<long>::add;
    return f(x) + Sum<int>::add(1);
}
#endif
