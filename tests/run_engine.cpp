// usage: run_engine in.f32 out.f32 sr amount rt60 earlyMs maxRed smooth mix
#include "../Source/DereverbEngine.h"
#include <cstdio>
#include <cstdlib>
int main (int argc, char** argv)
{
    if (argc < 10) return 1;
    FILE* f = fopen (argv[1], "rb"); std::vector<float> x;
    float v; while (fread (&v, 4, 1, f) == 1) x.push_back (v); fclose (f);
    dvb::Params p; double sr = atof (argv[3]);
    p.amount = (float) atof (argv[4]); p.rt60 = (float) atof (argv[5]); p.earlyMs = (float) atof (argv[6]);
    p.maxReduceDb = (float) atof (argv[7]); p.smoothing = (float) atof (argv[8]); p.mix = (float) atof (argv[9]);
    dvb::Channel ch; ch.prepare (sr); ch.setParams (p);
    std::vector<float> y (x.size());
    for (size_t i = 0; i < x.size(); ++i) y[i] = ch.process (x[i]);
    f = fopen (argv[2], "wb"); fwrite (y.data(), 4, y.size(), f); fclose (f);
}
