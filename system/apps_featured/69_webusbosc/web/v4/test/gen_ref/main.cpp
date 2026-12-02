#include <stdio.h>
#include "Settings.h"
#include "Generator/Core/CoreGenerator.h"
CSettings Settings;
int main(int argc, char** argv)
{
  // wave freq ampl% offset% mod rate depth dds
  double cases[][8] = {{1,1000,100,50,0,10,50,1},{1,1234.5,100,50,0,10,50,1},{5,1e6,100,50,0,10,50,1},{3,50e3,80,40,0,10,50,1},
    {6,10,100,50,0,10,50,1},{0,0,100,37,0,10,50,1},{8,100,100,50,0,10,50,1},{1,10000,100,50,1,500,50,1},{4,2000,60,50,2,100,20,1},
    {2,333.3,100,50,0,0,0,1},{9,700,100,50,0,0,0,1},{1,77777,100,50,0,0,0,0},{1,0.5,30,20,0,0,0,1}};
  for (auto& c : cases) {
    Settings.Gen.Wave = (int)c[0]; Settings.Gen.nFrequency = c[1]; Settings.Gen.nScale = (int)(c[2]/100*65536 + 0.5);
    Settings.Gen.nOffset = (int)(c[3]/100*65536 + 0.5); Settings.Gen.nModMode = (int)c[4]; Settings.Gen.fModRate = c[5]; Settings.Gen.fModDepth = c[6];
    Settings.Gen.nDds = (int)c[7]; Settings.Gen.nDuty = 50; Settings.Gen.fSweepFrom = 100; Settings.Gen.fSweepTo = 1000;
    CCoreGenerator::Update();
    int n = CCoreGenerator::GetRamLen(); ui16* p = CCoreGenerator::GetRamDac(); unsigned sum = 0;
    for (int i = 0; i < n; i++) sum = sum * 31 + p[i];
    printf("%g %g psc=%d arr=%d samples=%d len=%d sum=%u real=%.4f\n", c[0], c[1], Settings.Gen.nPsc, Settings.Gen.nArr, Settings.Gen.nSamples, n, sum, CCoreGenerator::GetFrequency());
  }
}
