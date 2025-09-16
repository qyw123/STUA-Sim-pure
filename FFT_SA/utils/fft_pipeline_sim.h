/**
 * @file fft_pipeline_sim.h
 * @brief FFT多级流水线延时模拟器 - 通用版本
 * 
 * 用于估计多帧在FftMultiStage中各级流水线执行时的并行延时。
 * 支持不同的硬件配置(FFT_TLM_N)和实际FFT大小，考虑bypass机制。
 * 
 * @version 2.0
 * @date 2025-09-11
 */

#ifndef FFT_PIPELINE_SIM_H
#define FFT_PIPELINE_SIM_H

#include <iostream>
#include <iomanip>
#include <vector>
#include <string>
#include <sstream>
#include <cmath>
#include <algorithm>
#include <map>
#include <stdexcept>
#include "config.h"

using namespace std;

/**
 * @brief FFT多级流水线延时模拟器
 * 
 * 模拟真实的流水线并行执行，支持bypass机制
 */
class PipelineLatencySimulator {
public:
    struct StageConfig {
        string name;           // Stage名称
        unsigned latency;      // Stage延时(周期数)
        unsigned stage_idx;    // Stage索引
        bool is_compute;       // 是否是计算stage(true)还是shuffle(false)
        bool is_bypassed;      // 是否被bypass
    };
    
    struct FrameTimeline {
        unsigned frame_id;                          // 帧ID
        vector<pair<unsigned, unsigned>> stage_windows; // 各stage的[开始时间, 结束时间]
        unsigned total_start_time;                  // 总开始时间
        unsigned total_completion_time;             // 总完成时间
        unsigned active_stages;                     // 活跃的stage数量
    };
    
    struct PipelineAnalysis {
        vector<FrameTimeline> frame_timelines;      // 各帧时间线
        unsigned total_pipeline_cycles;             // 流水线总周期数
        float pipeline_throughput;                  // 流水线吞吐率(帧/周期)
        unsigned serial_total_cycles;               // 串行模式总周期数
        float speedup_ratio;                        // 加速比
        unsigned first_frame_latency;               // 第一帧延时
        unsigned steady_state_throughput_cycles;    // 稳态吞吐周期
        unsigned num_bypassed_stages;               // bypass的stage数量
    };

private:
    unsigned fft_tlm_n;                            // 硬件支持的最大FFT点数
    unsigned actual_fft_size;                      // 实际计算的FFT点数
    unsigned num_frames;                           // 帧数
    unsigned num_hardware_stages;                  // 硬件stage数量 (log2(fft_tlm_n))
    unsigned num_active_stages;                    // 活跃stage数量 (log2(actual_fft_size))
    vector<StageConfig> stages;                    // 流水线stage配置
    map<unsigned, unsigned> stage_occupation;      // 记录每个stage当前被哪一帧占用
    
public:
    /**
     * @brief 构造函数 - 通用FFT流水线配置
     * @param fft_n 硬件支持的最大FFT点数 (FFT_TLM_N)
     * @param actual_size 实际计算的FFT点数
     * @param frames 测试帧数
     */
    PipelineLatencySimulator(unsigned fft_n, unsigned actual_size, unsigned frames) 
        : fft_tlm_n(fft_n), actual_fft_size(actual_size), num_frames(frames) {
        
        // 验证参数
        if ((fft_n & (fft_n - 1)) != 0 || (actual_size & (actual_size - 1)) != 0) {
            throw runtime_error("FFT sizes must be power of 2");
        }
        if (actual_size > fft_n) {
            throw runtime_error("Actual FFT size cannot exceed hardware capability");
        }
        
        num_hardware_stages = static_cast<unsigned>(log2(fft_n));
        num_active_stages = static_cast<unsigned>(log2(actual_size));
        
        // 构建stage配置
        build_stage_configuration();
    }
    
    /**
     * @brief 计算多帧流水线执行时序
     * @return 完整的流水线分析结果
     */
    PipelineAnalysis simulate_pipeline_execution() {
        PipelineAnalysis analysis;
        analysis.frame_timelines.resize(num_frames);
        analysis.num_bypassed_stages = num_hardware_stages - num_active_stages;
        
        // 清空stage占用表
        stage_occupation.clear();
        
        // 模拟流水线执行
        vector<unsigned> frame_ready_times(num_frames, 0);
        
        for (unsigned frame = 0; frame < num_frames; frame++) {
            analysis.frame_timelines[frame] = compute_frame_timeline_with_pipeline(frame, frame_ready_times);
        }
        
        // 计算整体性能指标
        compute_performance_metrics(analysis);
        
        return analysis;
    }

    /**
     * @brief 获取流水线分析的关键指标
     * @param analysis 分析结果
     * @return 关键性能指标值（总周期数）
     */
    unsigned get_pipeline_latency(const PipelineAnalysis& analysis) {
        return analysis.total_pipeline_cycles;
    }
    
    /**
     * @brief 获取第一帧的延时
     * @param analysis 分析结果
     * @return 第一帧从输入到输出的总延时
     */
    unsigned get_first_frame_latency(const PipelineAnalysis& analysis) {
        return analysis.first_frame_latency;
    }
    
    /**
     * @brief 获取稳态吞吐周期
     * @param analysis 分析结果
     * @return 稳态下每帧的间隔周期
     */
    unsigned get_steady_state_interval(const PipelineAnalysis& analysis) {
        return analysis.steady_state_throughput_cycles;
    }
    
    /**
     * @brief 获取加速比
     * @param analysis 分析结果
     * @return 相对于串行执行的加速比
     */
    float get_speedup_ratio(const PipelineAnalysis& analysis) {
        return analysis.speedup_ratio;
    }
    
    /**
     * @brief 获取流水线吞吐率
     * @param analysis 分析结果
     * @return 帧/周期的吞吐率
     */
    float get_throughput(const PipelineAnalysis& analysis) {
        return analysis.pipeline_throughput;
    }

private:
    /**
     * @brief 构建stage配置
     */
    void build_stage_configuration() {
        stages.clear();
        
        // 计算bypass的stage数量
        unsigned num_bypassed = num_hardware_stages - num_active_stages;
        
        // 构建完整的硬件stage链
        for (unsigned i = 0; i < num_hardware_stages; i++) {
            // 添加计算stage
            StageConfig compute_stage;
            compute_stage.name = "Stage" + to_string(i);
            compute_stage.stage_idx = i;
            compute_stage.is_compute = true;
            
            // 判断是否被bypass
            if (i < num_bypassed) {
                compute_stage.is_bypassed = true;
                compute_stage.latency = BYPASS_OPERATION_CYCLES;
            } else {
                compute_stage.is_bypassed = false;
                compute_stage.latency = FFT_OPERATION_CYCLES;
            }
            stages.push_back(compute_stage);
            
            // 添加shuffle (除了最后一个stage)
            if (i < num_hardware_stages - 1) {
                StageConfig shuffle_stage;
                shuffle_stage.name = "Shuffle" + to_string(i);
                shuffle_stage.stage_idx = i;
                shuffle_stage.is_compute = false;
                shuffle_stage.latency = SHUFFLE_OPERATION_CYCLES;
                
                // Shuffle在对应的compute stage被bypass时不执行
                shuffle_stage.is_bypassed = (i < num_bypassed);
                if (shuffle_stage.is_bypassed) {
                    shuffle_stage.latency = 0;  // bypass的shuffle不产生延时
                }
                stages.push_back(shuffle_stage);
            }
        }
    }
    
    /**
     * @brief 计算单帧在流水线中的执行时间线
     * @param frame_id 帧ID
     * @param frame_ready_times 各帧准备就绪的时间
     * @return 该帧的完整时间线
     */
    FrameTimeline compute_frame_timeline_with_pipeline(unsigned frame_id, 
                                                       vector<unsigned>& frame_ready_times) {
        FrameTimeline timeline;
        timeline.frame_id = frame_id;
        timeline.stage_windows.resize(stages.size());
        timeline.active_stages = 0;
        
        // 计算帧可以开始的时间
        unsigned frame_start_time = 0;
        
        // 规则1: 每个FFT_OPERATION_CYCLES可以启动一个新帧（如果有活跃的计算stage）
        if (frame_id > 0 && num_active_stages > 0) {
            frame_start_time = frame_id * FFT_OPERATION_CYCLES;
        }
        
        // 规则2: 必须等待前一帧离开第一个活跃的计算stage
        if (frame_id > 0) {
            // 找到第一个活跃的计算stage
            for (const auto& stage : stages) {
                if (stage.is_compute && !stage.is_bypassed) {
                    // 确保前一帧已经离开这个stage
                    unsigned prev_frame_stage_end = frame_ready_times[frame_id - 1];
                    if (prev_frame_stage_end > frame_start_time) {
                        frame_start_time = prev_frame_stage_end;
                    }
                    break;
                }
            }
        }
        
        timeline.total_start_time = frame_start_time;
        unsigned current_time = frame_start_time;
        
        // 逐stage计算时间窗口
        for (size_t i = 0; i < stages.size(); i++) {
            unsigned stage_start = current_time;
            unsigned stage_end = current_time + stages[i].latency;
            
            timeline.stage_windows[i] = {stage_start, stage_end};
            current_time = stage_end;
            
            if (!stages[i].is_bypassed) {
                timeline.active_stages++;
            }
        }
        
        timeline.total_completion_time = current_time;
        
        // 更新第一个活跃计算stage的离开时间
        if (frame_id < frame_ready_times.size()) {
            for (size_t i = 0; i < stages.size(); i++) {
                if (stages[i].is_compute && !stages[i].is_bypassed) {
                    frame_ready_times[frame_id] = timeline.stage_windows[i].second;
                    break;
                }
            }
        }
        
        return timeline;
    }
    
    /**
     * @brief 计算性能指标
     * @param analysis 分析结果引用
     */
    void compute_performance_metrics(PipelineAnalysis& analysis) {
        if (analysis.frame_timelines.empty()) return;
        
        // 第一帧延时
        analysis.first_frame_latency = analysis.frame_timelines[0].total_completion_time;
        
        // 找到最后完成的帧时间
        unsigned max_completion_time = 0;
        for (const auto& timeline : analysis.frame_timelines) {
            max_completion_time = max(max_completion_time, timeline.total_completion_time);
        }
        
        analysis.total_pipeline_cycles = max_completion_time;
        
        // 计算吞吐率（帧/周期）
        if (max_completion_time > 0) {
            analysis.pipeline_throughput = float(num_frames) / float(max_completion_time);
        }
        
        // 计算稳态吞吐周期（理想情况下等于FFT_OPERATION_CYCLES）
        if (num_active_stages > 0) {
            analysis.steady_state_throughput_cycles = FFT_OPERATION_CYCLES;
        } else {
            analysis.steady_state_throughput_cycles = 0;
        }
        
        // 计算串行模式总周期
        unsigned serial_frame_cycles = 0;
        for (const auto& stage : stages) {
            if (!stage.is_bypassed) {
                serial_frame_cycles += stage.latency;
            }
        }
        analysis.serial_total_cycles = num_frames * serial_frame_cycles;
        
        // 计算加速比
        if (analysis.total_pipeline_cycles > 0) {
            analysis.speedup_ratio = float(analysis.serial_total_cycles) / float(analysis.total_pipeline_cycles);
        }
    }
    
    /**
     * @brief 获取配置信息字符串
     * @return 配置描述
     */
    string get_configuration_string() const {
        stringstream ss;
        ss << "FFT_TLM_N=" << fft_tlm_n 
           << ", Actual_Size=" << actual_fft_size 
           << ", Frames=" << num_frames;
        return ss.str();
    }
    
    /**
     * @brief 静态辅助函数：计算给定配置的理论最大吞吐率
     * @param fft_n 硬件FFT大小
     * @param actual_size 实际FFT大小
     * @return 理论最大吞吐率（帧/周期）
     */
    static float calculate_theoretical_throughput(unsigned fft_n, unsigned actual_size) {
        if (actual_size > fft_n || actual_size == 0) return 0;
        
        unsigned active_stages = static_cast<unsigned>(log2(actual_size));
        if (active_stages == 0) return 0;
        
        // 理论上每FFT_OPERATION_CYCLES可以处理一帧
        return 1.0f / FFT_OPERATION_CYCLES;
    }
};

#endif // FFT_PIPELINE_SIM_H