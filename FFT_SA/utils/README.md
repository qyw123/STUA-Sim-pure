# FFT多级流水线延时模拟器

## 概述

FFT多级流水线延时模拟器是一个独立的性能分析工具，用于评估不同规模FFT在硬件加速器上的执行延时。该模拟器支持从8点到262,144点的FFT规模，并能够智能分析2D分解策略对流水线性能的影响。

## 文件结构

### 1. `fft_pipeline_sim.h`
**主要功能：** 流水线延时模拟器的核心类定义和接口声明

#### 核心类：PipelineLatencySimulator
- **功能：** 模拟多帧FFT在硬件流水线上的执行时序
- **特点：** 
  - 不修改SystemC硬件模型，作为独立分析工具
  - 支持三层分解策略（Level 0/1/2）
  - 自动计算DDR传输延时和流水线并行度

#### 主要数据结构：
```cpp
struct StageConfig {
    string name;           // Stage名称
    unsigned latency;      // Stage延时(周期数)
    unsigned stage_idx;    // Stage索引
};

struct FrameTimeline {
    unsigned frame_id;                          // 帧ID
    vector<pair<unsigned, unsigned>> stage_windows; // 各stage的[开始时间, 结束时间]
    unsigned total_start_time;                  // 总开始时间
    unsigned total_completion_time;             // 总完成时间
};

struct PipelineAnalysis {
    vector<FrameTimeline> frame_timelines;      // 各帧时间线
    unsigned total_pipeline_cycles;             // 流水线总周期数
    float pipeline_throughput;                  // 流水线吞吐率(帧/周期)
    unsigned serial_total_cycles;               // 串行模式总周期数
    float speedup_ratio;                        // 加速比
    unsigned ddr_read_cycles;                   // DDR读取延时
    unsigned ddr_write_cycles;                  // DDR写入延时
    unsigned total_with_ddr_cycles;             // 包含DDR的总延时
};
```

#### 关键方法：
- `configure_fft_pipeline(unsigned fft_points)` - 配置直接FFT流水线
- `configure_decomposed_pipeline(const DecompositionInfo& decomp_info)` - 配置基于分解策略的流水线
- `simulate_pipeline_execution()` - 执行流水线仿真
- `calculate_fft_latency_with_hardware(unsigned fft_size)` - 计算考虑硬件约束的FFT延时
- `print_pipeline_analysis_report(const PipelineAnalysis& analysis)` - 打印分析报告

### 2. `fft_pipeline_sim.cpp`
**主要功能：** 流水线延时模拟器的核心实现

#### 实现的关键算法：

##### 2.1 分解感知的流水线配置
```cpp
// Level 1: 单层2D分解 (N = N2×N1)
// - Stage 1: N1个列FFT (每个N2点)
// - Stage 2: Twiddle因子处理
// - Stage 3: N2个行FFT (每个N1点)

// Level 2: 嵌套2D分解 (大规模FFT)
// - 递归计算子分解的延时
// - 考虑多层嵌套的额外开销
```

##### 2.2 延时计算模型
- **直接FFT延时：** `stages × FFT_OPERATION_CYCLES + (stages-1) × SHUFFLE_OPERATION_CYCLES`
- **分解FFT延时：** 递归计算各子FFT延时之和 + Twiddle处理延时
- **DDR传输延时：** 基于数据量和带宽计算，考虑分解策略的额外存储需求

##### 2.3 改进的Level 2处理
```cpp
// 修复后的Level 2延时计算
if (outer_n2 > FFT_TLM_N) {
    // N2需要嵌套2D分解
    single_n2_fft_latency = 
        inner_col_latency * inner_n2_cols +  // 内层列FFT
        inner_twiddle_latency +               // twiddle处理
        inner_row_latency * inner_n2_rows;    // 内层行FFT
    
    col_fft_total_latency = single_n2_fft_latency * outer_n1;
}
```

### 3. `fft_pipeline_sim_impl.h`
**主要功能：** 分解策略感知的流水线配置实现

#### 主要内容：
- 包含需要访问`DecompositionInfo`完整定义的方法实现
- 处理FFT_initiator_utils.h的依赖关系
- 实现构造函数和配置方法的模板代码

#### 关键实现：
```cpp
// 基于分解信息构造模拟器
PipelineLatencySimulator(unsigned frames, const DecompositionInfo& decomp_info)

// 配置分解感知的流水线
void configure_decomposed_pipeline(const DecompositionInfo& decomp_info)
```

## 使用示例

### 1. 直接FFT模式
```cpp
// 8点FFT，无需分解
PipelineLatencySimulator sim(10, 8);  // 10帧，8点FFT
auto analysis = sim.simulate_pipeline_execution();
sim.print_pipeline_analysis_report(analysis);
```

### 2. Level 1分解模式
```cpp
// 64点FFT = 8×8分解
auto decomp_info = analyze_decomposition_strategy(64, FFT_TLM_N);
PipelineLatencySimulator sim(10, decomp_info);
auto analysis = sim.simulate_pipeline_execution();
```

### 3. Level 2嵌套分解模式
```cpp
// 256点FFT，需要嵌套分解
auto decomp_info = analyze_decomposition_strategy(256, FFT_TLM_N);
PipelineLatencySimulator sim(10, decomp_info);
auto analysis = sim.simulate_pipeline_execution();
// 自动处理递归分解的延时计算
```

## 性能分析功能

### 1. 流水线并行度分析
- 多帧重叠执行的时序图
- 各阶段的并行执行窗口
- 流水线吞吐率计算

### 2. DDR带宽影响分析
- DDR读写延时建模
- 考虑分解策略的存储开销（Level 1需要3倍存储）
- 带宽瓶颈识别

### 3. 加速比评估
- 串行执行 vs 流水线并行执行
- 实际加速比计算
- 性能瓶颈分析

### 4. 可视化输出
```
Pipeline Execution Visualization:
  Time:           0         10         20         30         40
  Scale: |.........|.........|.........|.........|.........|
  
  Column_FFTs:   00000000001111111111222222222233333333334444
  Twiddle:                           00001111222233334444
  Row_FFTs:                                      0000111122223333
  
  Legend: 0,1,2,3... = Frame IDs executing in each stage
```

## 配置参数

### 硬件参数（config.h）
- `FFT_OPERATION_CYCLES = 20` - FFT蝶型运算延时
- `BYPASS_OPERATION_CYCLES = 1` - 旁路级延时
- `SHUFFLE_OPERATION_CYCLES = 2` - 混洗运算延时
- `TWIDDLE_PROCESSING_CYCLES` - 旋转因子处理延时

### 系统参数（const.h）
- `FFT_TLM_N = 8` - 硬件基础FFT大小
- `DDR_LATENCY` - DDR访问延时
- `DDR_DATA_WIDTH` - DDR数据宽度

## 关键技术创新

### 1. 分解感知的延时建模
- 自动识别最优分解策略
- 递归计算嵌套分解延时
- 考虑硬件bypass机制

### 2. 精确的流水线时序模拟
- 帧间重叠执行建模
- 多级流水线阶段管理
- 资源冲突检测

### 3. 综合性能评估
- 计算效率分析
- 内存带宽利用率
- 自动生成优化建议

## 已知限制

1. 最大支持262,144点FFT（2^18）
2. 仅支持2的幂次FFT大小
3. DDR延时模型简化，未考虑burst传输优化
4. 未建模cache命中率影响

## 未来改进方向

1. 支持混合基FFT（非2的幂次）
2. 更精确的DDR传输模型
3. 考虑功耗的性能评估
4. 支持批处理FFT优化

## 相关文件

- `FFT_initiator_utils.h/cpp` - FFT分解策略分析
- `config.h` - 硬件延时配置
- `const.h` - 系统常量定义
- `complex_types.h` - 复数类型定义

## 维护说明

更新延时模型时需要：
1. 修改config.h中的硬件延时参数
2. 更新calculate_fft_latency_with_hardware()函数
3. 验证各分解级别的延时计算正确性
4. 运行test_pipeline_latency.sh进行回归测试