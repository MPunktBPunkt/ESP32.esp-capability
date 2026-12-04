#pragma once

namespace caphw {

/**
 * One product capture cycle: prepare_rx path 0, then dump_once of 256 words
 * at rate code 0. The sample count is the minimum dump_once accepts.
 * The lane word is written back afterwards because dump_once leaves it.
 * No other capture sequence is implemented.
 */
void labCap1();

}  // namespace caphw
