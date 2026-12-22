#include "render_metrics.h"
#include <cassert>
#include <limits>
#include <sstream>
int main(){
 vrx::TimingSamples samples;std::ostringstream output;
 samples.add(-1);samples.add(std::numeric_limits<double>::quiet_NaN());samples.write(output);assert(output.str()=="null");
 output.str("");for(int i=0;i<100;i++)samples.add(i);samples.write(output);
 assert(output.str()=="{\"n\":100,\"p50\":50,\"p95\":95,\"max\":99}");
 output.str("");samples.write(output);assert(output.str()=="null");
 vrx::RenderMetrics metrics;output.str("");metrics.present.add(2);metrics.report(output,"KMSDRM",false);
 assert(output.str().find("\"gpu_finish_wait_ms\":null")!=std::string::npos);
 assert(output.str().find("\"scanout_ms\":null,\"g2g_ms\":null")!=std::string::npos);
}
