/* C in a Quick Library: near and far data, initialized or not */
static int near_init = 1000;
static int near_zero;
int near_common;
static long __far far_init = 500000L;
long __far far_common[300];

int __cdecl counter(int x)
{
    near_zero += x;
    near_common += 2;
    return near_init + near_zero + near_common;
}

long __cdecl addfar(long x)
{
    far_init += x;
    far_common[299] += 1;
    return far_init + far_common[299];
}
