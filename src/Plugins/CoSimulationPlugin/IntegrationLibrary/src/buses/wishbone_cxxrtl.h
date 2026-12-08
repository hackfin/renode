#ifndef Wishbone_CXXRTL_H
#define Wishbone_CXXRTL_H

// CXXRTL Wishbone interface
//
// (c) 2025, section5.se

#include "bus.h"

#include <cxxrtl/cxxrtl.h>

using namespace cxxrtl;

class WishboneCXXRTL;

struct sim_context {
	struct module *module;
	WishboneCXXRTL* wishbone;
	long unsigned int cycle;
	long unsigned int flush;
};


class WishboneCXXRTLBase
{

public:
    value<1>   *wb_clk;
    value<1>   *wb_rst;
    value<32>  *wb_addr;
    value<32>  *wb_rd_dat;
    value<32>  *wb_wr_dat;
    value<1>   *wb_we;
    value<4>   *wb_sel;
    value<1>   *wb_stb;
    value<1>   *wb_ack;
    value<1>   *wb_cyc;
    // value<1>   wb_stall = nullptr;
    uint8_t   granularity;
    uint8_t   addr_lines;
	value<16>  *irq; // IRQ lines that correspond to a message
	value<16>  *irqack; // Optional IRQ feedback acknowledge
    uint16_t   irqlat; // IRQ latched
};


class WishboneCXXRTL : public WishboneCXXRTLBase, public BaseTargetBus
{
	bool state;
	public:
	uint8_t irq_access[16];
	struct sim_context *sim;
    WishboneCXXRTL() { }
	// The Renode initAgent() method must initialize those according
	// to the configuration.
    void (*evaluateModel)(struct sim_context *top);
    void (*shutdownModel)(struct sim_context *top);
    virtual void tick(bool countEnable, uint64_t steps);
    void _tick();
    void _handle_irq();
    virtual void write(int width, uint64_t addr, uint64_t value);
    virtual uint64_t read(int width, uint64_t addr);
    virtual void reset();
    bool areSignalsConnected() { return true; }
    void timeoutTick(uint8_t *signal, uint8_t v, int timeout) override; // XXX REVISIT
    void timeoutTickCXXRTL(value<1> *signal, bool v, int timeout);

};
#endif
