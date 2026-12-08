// Wishbone CXXRTL variant
// (c) 2025, 2026 section5.se
//
// This file is to be compiled with a CXXRTL extension that builds a .so
// for import to Renode
//
// There is a major issue with the way the GPIO lines are handled, for
// instance when playing with DMA:
//
// Due to agent->handleInterrupts() synchronously triggering a transfer
// in the Renode soft DMA emulation and possibly entering ::read() or
// ::write(), we can not reenter handleInterrupts(). However, we need to
// signal a GPIO change in order to trigger an IRQ on the next available
// data. The way out of this dilemma (not wanting to change the DMA model)
// is to pipeline-delay (latch) the interrupt state, while responding
// with an irqack immediately. Hence, upon IRQ asserting (high), another
// tick is performed that resets the GPIO event.
//
//
#include "wishbone_cxxrtl.h"
#include <cstdio>
#include <string>
#include "../renode_bus.h"


// CXXRTL specific synchronous wishbone variant
//
// This allows only a strobe length of one clock cycle during an
// access cycle (bus.cyc), i.e. it will not remain asserted during the
// wait period for a bus.ack.
// The reason for this is that we don't want double-writes to occur
// in the simple memory mapped range interface.

void WishboneCXXRTL::_tick()
{
	wb_clk->set<bool>(true);
	evaluateModel(sim);
	wb_clk->set<bool>(false);
	evaluateModel(sim);
}

void WishboneCXXRTL::_handle_irq()
{
	uint16_t _irq;

	_irq = irq->get<uint16_t>();

	irqlat = _irq;

	irq_access[0] = irqlat & 1;
	irq_access[1] = (irqlat >> 1) & 1;
	irq_access[2] = (irqlat >> 2) & 1;
	irq_access[3] = (irqlat >> 3) & 1;

	irqack->set<uint16_t>(_irq);

}

void WishboneCXXRTL::tick(bool countEnable, uint64_t steps = 1)
{
	uint32_t i;

	for(i = 0; i < steps; i++) {
		_tick();
	}

	_handle_irq();

	agent->handleInterrupts();

}

void WishboneCXXRTL::timeoutTickCXXRTL(value<1> *signal, bool v,
	int timeout = DEFAULT_TIMEOUT)
{

	unsigned long tc;
	unsigned long t1 = timeout;
	std::string expected = v ? "true" : "false";

	// Do a delta cycle, just in case
	sim->module->step();

	tc = sim->cycle;

	while(signal->get<bool>() != v && timeout > 0) {
		_tick();
		timeout--;
	}

	if(timeout == 0) {
		wb_addr->set<uint32_t>(0xdeadbeef); // XXX DEBUG
		wb_sel->set<uint8_t>(10); // XXX DEBUG
		wb_clk->set<bool>(true);  // Mark failure
		shutdownModel(sim);
		printf("TIMED OUT (%ld) AT attempt%ld\n", t1, tc);
		throw std::runtime_error("Bus timeout waiting for ACK (" + expected + ") @" + std::to_string(tc));
	}
}

// This unvisited function is only here for compatibility to the base class
void WishboneCXXRTL::timeoutTick(uint8_t *signal, uint8_t v, int timeout)
{
	
}

/* Note: We must not call agent->handleInterrupt() inside read or write
 * routines as a DMA handler may trigger a transfer and cause a recursion.
 * Therefore, we have to maintain a IRQ pending state and handle everything
 * in ::tick().
 *
 * As the OnGPIO() handler requires a state change, we need to make sure
 * interrupt events are received by the Renode soft logic.
 * This is either done by the firmware clearing the interrupt condition
 * or the peripheral logic reacting to the irqack signal.
 */

void WishboneCXXRTL::write(int width, uint64_t addr, uint64_t val)
{
	if(width < granularity ) {
		char out[80];
		char msg[] = "Unexpected write width %d";
		sprintf(out, msg, width);
		shutdownModel(sim);
		throw out;
	}

	wb_we->set<bool>(true);
	wb_sel->set<uint8_t>((1 << width) - 1);
	wb_cyc->set<bool>(true);
	wb_stb->set<bool>(true);

	wb_addr->set<uint64_t>(addr >> (32 - addr_lines));
	wb_wr_dat->set<uint64_t>(val);

	// Make sure we strobe only for one cycle
	_tick();
	wb_we->set<bool>(false);
	wb_stb->set<bool>(false);

	timeoutTickCXXRTL(wb_ack, true, 1000);

	wb_cyc->set<bool>(false);

	timeoutTickCXXRTL(wb_ack, false);

	tick(false);

}

static int g_debug = 0;

uint64_t WishboneCXXRTL::read(int width, uint64_t addr)
{
	static char msg[] = "Unexpected read width %d\0";
	char out[80];

	if(width > granularity) {
		sprintf(out, msg, width);
		throw out;
	}

	// pthread_mutex_lock(&lock);
	// g_debug++;
//	if (g_debug > 1) {
//		printf("DEBUG THREAD ENTRY %d / %08lx\n", g_debug, addr);
//	}
	// pthread_mutex_unlock(&lock);


	wb_we->set<bool>(false);
	wb_sel->set<uint8_t>((1 << width) - 1);
	wb_cyc->set<bool>(true);
	wb_stb->set<bool>(true);
	wb_addr->set<uint64_t>(addr >> (32 - addr_lines));

	// Make sure we strobe only for one clock pulse

	_tick();
	wb_stb->set<bool>(false);

	wb_sel->set<uint8_t>(4); // XXX DEBUG

	timeoutTickCXXRTL(wb_ack, true);

	wb_cyc->set<bool>(false);
	// wb_sel->set<uint8_t>(0);

	uint64_t result = wb_rd_dat->get<uint64_t>();

	timeoutTickCXXRTL(wb_ack, false);
	// wb_sel->set<uint8_t>(0); // XXX DEBUG
	tick(false);

	return result;
}

// This is called by `machine Reset` or
// particularely by a `<peripheral_id> Reset` monitor command.
// In our models, this is actually a soft reset of the peripherals and
// restores the MMR registers to their reset defaults.
// This is however *not* a power up reset. This needs to be performed for
// external models using a different channel (implementation specific).

void WishboneCXXRTL::reset()
{
	irqlat = 0;
	wb_rst->set<bool>(true);
	for (int i = 0; i < 4; i++) {
		_tick();
	}
	wb_rst->set<bool>(false);
	_tick();
}
