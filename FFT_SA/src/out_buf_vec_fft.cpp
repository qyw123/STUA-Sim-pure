/**
 * @file out_buf_vec_fft.cpp
 * @brief FFT output buffer vector module implementation with real/imaginary separation
 */

#ifndef OUT_BUF_VEC_FFT_CPP
#define OUT_BUF_VEC_FFT_CPP

#include "../include/out_buf_vec_fft.h"
#include <iostream>


// ========== Constructor Implementation ==========
template<typename T, int NUM_PE, int FIFO_DEPTH>
OUT_BUF_VEC_FFT<T, NUM_PE, FIFO_DEPTH>::OUT_BUF_VEC_FFT(sc_module_name name) :
    sc_module(name),
    data_i_y0("data_i_y0", NUM_PE),
    data_i_y1("data_i_y1", NUM_PE),
    data_i_y0_v("data_i_y0_v", NUM_PE),
    data_i_y1_v("data_i_y1_v", NUM_PE),
    data_o_vec("data_o_vec", NUM_FIFOS),
    rd_valid_o_vec("rd_valid_o_vec", NUM_FIFOS),
    wr_ready_o_vec("wr_ready_o_vec", NUM_FIFOS),
    fifo_array("fifo_array", NUM_FIFOS),
    data_ready_vec("data_ready_vec", NUM_FIFOS),
    internal_data_i_vec("internal_data_i_vec", NUM_FIFOS),
    internal_wr_en_vec("internal_wr_en_vec", NUM_FIFOS),
    internal_rd_start_vec("internal_rd_start_vec", NUM_FIFOS)
{
    std::cout << sc_time_stamp() << ": [" << this->name() 
              << "] Initializing OUT_BUF_VEC_FFT module (NUM_PE=" << NUM_PE 
              << ", FIFO_DEPTH=" << FIFO_DEPTH << ")" << std::endl;

    // ========== FIFO Array Connections ==========
    for (int i = 0; i < NUM_FIFOS; ++i) {
        // Basic control signal connections
        fifo_array[i].clk_i(clk_i);
        fifo_array[i].rst_i(rst_i);
        
        // Write port connections
        fifo_array[i].data_i(internal_data_i_vec[i]);
        fifo_array[i].wr_start_i(wr_start_i);
        fifo_array[i].wr_en_i(internal_wr_en_vec[i]);
        fifo_array[i].wr_ready_o(wr_ready_o_vec[i]);
        
        // Read port connections
        fifo_array[i].data_o(data_o_vec[i]);
        fifo_array[i].rd_start_i(internal_rd_start_vec[i]);
        fifo_array[i].rd_valid_o(rd_valid_o_vec[i]);
        
        // Status connections
        fifo_array[i].data_ready_o(data_ready_vec[i]);
    }
    
    // ========== Process Registration ==========
    SC_METHOD(unified_control_driver);
    sensitive << clk_i.pos();
    for (int i = 0; i < NUM_FIFOS; ++i) {
        sensitive << data_ready_vec[i];
    }
    // Add sensitivity to input data valid signals for data-driven operation
    for (int i = 0; i < NUM_PE; ++i) {
        sensitive << data_i_y0_v[i];
        sensitive << data_i_y1_v[i];
    }
    dont_initialize();
    
    // ========== Initial State ==========
    reset_internal_state();
    
    std::cout << sc_time_stamp() << ": [" << this->name() 
              << "] OUT_BUF_VEC_FFT initialization completed" << std::endl;
}

// ========== Internal State Reset Method ==========
template<typename T, int NUM_PE, int FIFO_DEPTH>
void OUT_BUF_VEC_FFT<T, NUM_PE, FIFO_DEPTH>::reset_internal_state() {
    ready_fifo_count = 0;
}

// ========== Unified Control Driver Process ==========
template<typename T, int NUM_PE, int FIFO_DEPTH>
void OUT_BUF_VEC_FFT<T, NUM_PE, FIFO_DEPTH>::unified_control_driver() {
    if (rst_i.read() == 0) {
        reset_internal_state();
        
        // Clear all internal signals
        for (int i = 0; i < NUM_FIFOS; ++i) {
            internal_data_i_vec[i].write(0);
            internal_wr_en_vec[i].write(false);
            internal_rd_start_vec[i].write(false);
        }
        
        buffer_ready_o.write(false);
        buffer_empty_o.write(true);
        
        std::cout << sc_time_stamp() << ": [" << this->name() 
                  << "] Reset: cleared all control signals" << std::endl;
        return;
    }
    
    // ========== Data-Driven Complex Decomposition ==========
    // Clear write enable signals first
    for (int i = 0; i < NUM_FIFOS; ++i) {
        internal_wr_en_vec[i].write(false);
    }
    
    // Process complex inputs based on data validity (data-driven approach)
    for (int i = 0; i < NUM_PE; ++i) {
        // Process Y0[i] when data is valid
        if (data_i_y0_v[i].read()) {
            complex<T> complex_val = data_i_y0[i].read();
            
            // FIFO mapping: Y0[i] → index i*2 (real), i*2 + NUM_FIFOS/2 (imag)
            int real_fifo_idx = i * 2;  // 0, 2, 4, 6 for Y0[0-3]
            int imag_fifo_idx = real_fifo_idx + NUM_FIFOS / 2;  // 8, 10, 12, 14
            
            internal_data_i_vec[real_fifo_idx].write(complex_val.real);
            internal_wr_en_vec[real_fifo_idx].write(true);
            
            internal_data_i_vec[imag_fifo_idx].write(complex_val.imag);
            internal_wr_en_vec[imag_fifo_idx].write(true);
            
            // std::cout << sc_time_stamp() << ": [" << this->name() 
            //           << "] Y0[" << i << "] data valid: re=" << complex_val.real 
            //           << ", im=" << complex_val.imag << std::endl;
        }
        
        // Process Y1[i] when data is valid
        if (data_i_y1_v[i].read()) {
            complex<T> complex_val = data_i_y1[i].read();
            
            // FIFO mapping: Y1[i] → index i*2+1 (real), i*2+1 + NUM_FIFOS/2 (imag)
            int real_fifo_idx = i * 2 + 1;  // 1, 3, 5, 7 for Y1[0-3]
            int imag_fifo_idx = real_fifo_idx + NUM_FIFOS / 2;  // 9, 11, 13, 15
            
            internal_data_i_vec[real_fifo_idx].write(complex_val.real);
            internal_wr_en_vec[real_fifo_idx].write(true);
            
            internal_data_i_vec[imag_fifo_idx].write(complex_val.imag);
            internal_wr_en_vec[imag_fifo_idx].write(true);
            
            // std::cout << sc_time_stamp() << ": [" << this->name() 
            //           << "] Y1[" << i << "] data valid: re=" << complex_val.real 
            //           << ", im=" << complex_val.imag << std::endl;
        }
    }
    
    // ========== Direct Read Control ==========
    bool rd_start_active = rd_start_i.read();
    for (int i = 0; i < NUM_FIFOS; ++i) {
        internal_rd_start_vec[i].write(rd_start_active);
    }
    
    // ========== Smart Buffer Status Monitoring ==========
    int fft_size_real_val = fft_size_real.read();
    
    // Calculate which FIFOs should have data based on FFT size
    // For FFT size N, we expect data in specific FIFO patterns
    int expected_active_fifos = 0;
    int active_fifo_count = 0;
    
    if (fft_size_real_val > 0) {
        // Calculate expected FIFO pattern based on FFT size
        // For N-point FFT: we expect data in first N/2 real FIFOs and first N/2 imag FIFOs
        int fifos_per_half = fft_size_real_val / 2;
        expected_active_fifos = fft_size_real_val; // N/2 real + N/2 imag = N total
        
        // Count only the FIFOs that should have data
        for (int i = 0; i < fifos_per_half; ++i) {
            // Real half: FIFOs 0, 2, 4, 6, ... for different FFT sizes
            int real_fifo_idx = i * 2;
            if (real_fifo_idx < NUM_FIFOS && data_ready_vec[real_fifo_idx].read()) {
                active_fifo_count++;
            }
            
            // Imag half: FIFOs 8, 10, 12, 14, ... (offset by NUM_FIFOS/2)
            int imag_fifo_idx = real_fifo_idx + NUM_FIFOS / 2;
            if (imag_fifo_idx < NUM_FIFOS && data_ready_vec[imag_fifo_idx].read()) {
                active_fifo_count++;
            }
        }
    }
    
    // Debug output for troubleshooting
    static int prev_active_count = -1;
    static int prev_expected_count = -1;
    if (active_fifo_count != prev_active_count || expected_active_fifos != prev_expected_count) {
        std::cout << sc_time_stamp() << ": [" << this->name() 
                  << "] DEBUG: active_fifos=" << active_fifo_count
                  << ", expected=" << expected_active_fifos
                  << ", fft_size=" << fft_size_real_val << std::endl;
        prev_active_count = active_fifo_count;
        prev_expected_count = expected_active_fifos;
    }
    
    bool output_ready = (expected_active_fifos > 0) && (active_fifo_count == expected_active_fifos);
    bool all_empty = (active_fifo_count == 0);
    
    buffer_ready_o.write(output_ready);
    buffer_empty_o.write(all_empty);
}


#endif // OUT_BUF_VEC_FFT_CPP