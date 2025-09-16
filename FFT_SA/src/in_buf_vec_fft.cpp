/**
 * @file in_buf_vec_fft.cpp
 * @brief FFT input buffer vector module implementation file
 */

#ifndef IN_BUF_VEC_FFT_CPP
#define IN_BUF_VEC_FFT_CPP

#include "../include/in_buf_vec_fft.h"
#include <iostream>

// ========== Constructor Implementation ==========
template<typename T, int NUM_PE, int FIFO_DEPTH>
IN_BUF_VEC_FFT<T, NUM_PE, FIFO_DEPTH>::IN_BUF_VEC_FFT(sc_module_name name) :
    sc_module(name),
    data_i_vec("data_i_vec", NUM_FIFOS),
    wr_en_i("wr_en_i", NUM_FIFOS),
    wr_ready_o_vec("wr_ready_o_vec", NUM_FIFOS),
    data_o_group0("data_o_group0", GROUP_SIZE_MAX),
    rd_valid_group0("rd_valid_group0", GROUP_SIZE_MAX),
    data_o_group1("data_o_group1", GROUP_SIZE_MAX),
    rd_valid_group1("rd_valid_group1", GROUP_SIZE_MAX),
    fifo_array("fifo_array", NUM_FIFOS),
    data_ready_vec("data_ready_vec", NUM_FIFOS),
    rd_start_group0("rd_start_group0", GROUP_SIZE_MAX),
    rd_start_group1("rd_start_group1", GROUP_SIZE_MAX)

{
    // ========== FIFO Array Connections ==========
    for (int i = 0; i < NUM_FIFOS; ++i) {
        // Basic control signal connections
        fifo_array[i].clk_i(clk_i);
        fifo_array[i].rst_i(rst_i);
        
        // Write port connections
        fifo_array[i].data_i(data_i_vec[i]);
        fifo_array[i].wr_start_i(wr_start_i);
        fifo_array[i].wr_en_i(wr_en_i[i]);
        fifo_array[i].wr_ready_o(wr_ready_o_vec[i]);
        
        // Data ready status connections
        fifo_array[i].data_ready_o(data_ready_vec[i]);
    }
    
    // ========== Group0 FIFO Read Port Connections ==========
    // Group0: FIFO[0-N] -> data_o_group0[0-N], rd_valid_group0[0-N]
    for (int i = 0; i < GROUP_SIZE_MAX; ++i) {
        fifo_array[i].data_o(data_o_group0[i]);
        fifo_array[i].rd_start_i(rd_start_group0[i]);
        fifo_array[i].rd_valid_o(rd_valid_group0[i]);
    }
    
    // ========== Group1 FIFO Read Port Connections ==========
    // Group1: FIFO[N+1-2N-1] -> data_o_group1[0-N], rd_valid_group1[0-N]
    for (int i = 0; i < GROUP_SIZE_MAX; ++i) {
        int fifo_idx = GROUP_SIZE_MAX + i;  // FIFO[N+1-2N-1]
        fifo_array[fifo_idx].data_o(data_o_group1[i]);
        fifo_array[fifo_idx].rd_start_i(rd_start_group1[i]);
        fifo_array[fifo_idx].rd_valid_o(rd_valid_group1[i]);
    }
    
    // ========== Process Registration ==========
    SC_METHOD(simplified_control_driver);
    sensitive << clk_i.pos();
    dont_initialize();
    
    // ========== Initial State ==========
    reset_internal_state();
}

// ========== Internal State Reset Method ==========
template<typename T, int NUM_PE, int FIFO_DEPTH>
void IN_BUF_VEC_FFT<T, NUM_PE, FIFO_DEPTH>::reset_internal_state() {
    // Simplified state - only track essential ready counts
    group0_ready_count = 0;
    group1_ready_count = 0;
}

// ========== Simplified Control Driver Process ==========
template<typename T, int NUM_PE, int FIFO_DEPTH>
void IN_BUF_VEC_FFT<T, NUM_PE, FIFO_DEPTH>::simplified_control_driver() {
    if (rst_i.read() == 0) {
        reset_internal_state();
        stop_all_reads();
        groups_ready_o.write(false);
        groups_empty_o.write(true);
        std::cout << sc_time_stamp() << ": [" << this->name() 
                  << "] Reset: cleared all control signals" << std::endl;
        return;
    }
    
    // ========== Direct read control - no complex edge detection ==========
    bool rd_start_active = rd_start_i.read();
    if (rd_start_active) {
        // Directly start both groups when rd_start_i is active
        start_group_read(0);
        start_group_read(1);
    } else {
        // Stop all reads when rd_start_i is inactive
        stop_all_reads();
    }
    
    // ========== Count ready FIFOs for status ==========
    group0_ready_count = 0;
    group1_ready_count = 0;
    
    // Count Group0 ready FIFOs (FIFO[0-N])
    for (int i = 0; i < GROUP_SIZE_MAX; ++i) {
        if (data_ready_vec[i].read()) {
            group0_ready_count++;
        }
    }
    
    // Count Group1 ready FIFOs (FIFO[N+1-2N-1])
    for (int i = 0; i < GROUP_SIZE_MAX; ++i) {
        int fifo_idx = GROUP_SIZE_MAX + i;
        if (data_ready_vec[fifo_idx].read()) {
            group1_ready_count++;
        }
    }
    
    // ========== Simple status output ==========
    bool data_available = (group0_ready_count > 0) && (group1_ready_count > 0);
    bool all_empty = (group0_ready_count == 0) && (group1_ready_count == 0);
    
    groups_ready_o.write(data_available);
    groups_empty_o.write(all_empty);
}

// ========== Check if specified group is ready ==========
template<typename T, int NUM_PE, int FIFO_DEPTH>
bool IN_BUF_VEC_FFT<T, NUM_PE, FIFO_DEPTH>::check_group_ready(int group_idx) {
    if (group_idx == 0) {
        // Check Group0 (FIFO[0-N])
        for (int i = 0; i < GROUP_SIZE_MAX; ++i) {
            if (!data_ready_vec[i].read()) {
                return false;
            }
        }
        return true;
    } else if (group_idx == 1) {
        // Check Group1 (FIFO[N+1-2N-1])
        for (int i = 0; i < GROUP_SIZE_MAX; ++i) {
            int fifo_idx = GROUP_SIZE_MAX + i;
            if (!data_ready_vec[fifo_idx].read()) {
                return false;
            }
        }
        return true;
    }
    return false;
}

// ========== Start specified group read ==========
template<typename T, int NUM_PE, int FIFO_DEPTH>
void IN_BUF_VEC_FFT<T, NUM_PE, FIFO_DEPTH>::start_group_read(int group_idx) {
    if (group_idx == 0) {
        // Start Group0 all FIFO reads
        for (int i = 0; i < GROUP_SIZE_MAX; ++i) {
            rd_start_group0[i].write(true);
        }
    } else if (group_idx == 1) {
        // Start Group1 all FIFO reads
        for (int i = 0; i < GROUP_SIZE_MAX; ++i) {
            rd_start_group1[i].write(true);
        }
    }
}

// ========== Stop all read operations ==========
template<typename T, int NUM_PE, int FIFO_DEPTH>
void IN_BUF_VEC_FFT<T, NUM_PE, FIFO_DEPTH>::stop_all_reads() {
    // Stop Group0 reads
    for (int i = 0; i < GROUP_SIZE_MAX; ++i) {
        rd_start_group0[i].write(false);
    }
    
    // Stop Group1 reads
    for (int i = 0; i < GROUP_SIZE_MAX; ++i) {
        rd_start_group1[i].write(false);
    }
}

#endif // IN_BUF_VEC_FFT_CPP