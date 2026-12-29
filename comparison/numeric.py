import math
import sys
name = sys.argv[0].rsplit("-", 1)[1]
a, b, passes = {"numeric":(-16384,-16384,256), "wide":(40000,40000,256), "dot":(-16384,-8192,128)}[name]
xs = list(range(a,a+32768))
ys = xs if a==b else list(range(b,b+32768))
print(sum(math.sumprod(xs,ys) for _ in range(passes)))
