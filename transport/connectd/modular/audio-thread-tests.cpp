// SPDX-License-Identifier: GPL-3.0-or-later
// The sound goes on by itself while the control side is busy, and stops for good once the port is closed.
#define PCM_TRANSPORT_BUILD 1ULL
#include "worker.cpp"
#include <cassert>
static std::atomic<unsigned> outputs{0};
static std::atomic<bool> closed{false},broken{false};
// Like the console: waits until the grain before this one has played.
static int output(int port,const void*){
    assert(port==5&&!closed);
    static std::uint64_t next=0;auto now=micros();
    if(next>now){usleep(unsigned(next-now));now=micros();}
    next=std::max(next,now)+grain_us;++outputs;return broken?-9:0;
}
static int close_port(int port){assert(port==5);closed=true;return 0;}
int main(){
    api.output=output;api.close=close_port;
    status.port=5;status.state=Running;
    pthread_t t;assert(!pthread_create(&t,nullptr,audio_main,nullptr));
    usleep(50000);assert(!outputs);std::setbuf(stdout,nullptr); // not feeding yet
    feeding=true;usleep(1000000);   // the control side does nothing for a whole second
    const unsigned n=outputs;std::printf("grains in 1 s: %u\n",n);assert(n>=44&&n<=50);
    const auto before=now_ms();for(int i=0;i<20;++i)disconnect_client();
    assert(now_ms()-before<600);    // the lock is not hogged
    broken=true;usleep(100000);assert(output_error==-9&&!feeding);
    broken=false;feeding=true;usleep(50000);
    assert(close_audio()&&status.port<0);const unsigned last=outputs;
    usleep(100000);assert(outputs==last);
    std::puts("Audio thread tests passed");
    _exit(0);
}
