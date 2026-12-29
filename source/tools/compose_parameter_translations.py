"""Compose documented parameter labels from reviewed graphics terminology."""
import argparse
from collections import Counter
from pathlib import Path
import re
import sys
sys.dont_write_bytecode = True
from compose_node_translations import TERMS, PRODUCT_WORDS
from merge_ui_suggestions import atomic_json, load

WORDS = {
    'Absorption':'吸收', 'Absorbtion':'吸收', 'Accumulator':'累积器', 'Adaption':'适应',
    'Adaptive':'自适应', 'Advect':'平流', 'Advection':'平流', 'Affect':'影响',
    'Affected':'受影响', 'Affector':'影响器', 'Affects':'影响', 'Air':'空气',
    'Align':'对齐', 'Aligned':'对齐', 'Alignment':'对齐', 'Allow':'允许',
    'Always':'始终', 'Ambient':'环境', 'Anamorphic':'变形镜头', 'Anchor':'锚点',
    'Angular':'角向', 'Animate':'动画化', 'Animation':'动画', 'Antialias':'抗锯齿',
    'Aperture':'光圈', 'Apex':'顶点', 'Apply':'应用', 'Area':'区域', 'Arrow':'箭头',
    'Aspect':'宽高比', 'Atmosphere':'大气', 'Attack':'起音', 'Attenuation':'衰减',
    'Attraction':'吸引', 'Attribute':'属性', 'Audio':'音频', 'Auto':'自动',
    'Avatar':'化身', 'Avoidance':'避让', 'Axes':'轴', 'Axis':'轴', 'Background':'背景',
    'Backup':'备份', 'Bake':'烘焙', 'Baked':'已烘焙', 'Base':'基础', 'Bias':'偏移',
    'Blend':'混合', 'Blending':'混合', 'Blur':'模糊', 'Body':'身体', 'Border':'边框',
    'Bounce':'反弹', 'Bounding':'包围', 'Box':'盒体', 'Brightness':'亮度',
    'Buffer':'缓冲区', 'Camera':'摄像机', 'Capture':'采集', 'Centre':'中心',
    'Center':'中心', 'Channel':'通道', 'Channels':'通道', 'Clamp':'钳制',
    'Clamped':'钳制', 'Clip':'裁剪', 'Clipping':'裁剪', 'Collision':'碰撞',
    'Colour':'颜色', 'Color':'颜色', 'Cone':'圆锥', 'Connect':'连接',
    'Constant':'恒定', 'Constraint':'约束', 'Contrast':'对比度', 'Control':'控制',
    'Coordinate':'坐标', 'Coordinates':'坐标', 'Count':'数量', 'Cull':'剔除',
    'Curve':'曲线', 'Custom':'自定义', 'Dampening':'阻尼', 'Damping':'阻尼',
    'Data':'数据', 'Decay':'衰减', 'Default':'默认', 'Delay':'延迟', 'Density':'密度',
    'Depth':'深度', 'Detail':'细节', 'Diffuse':'漫反射', 'Direction':'方向',
    'Displace':'置换', 'Displacement':'置换', 'Distance':'距离', 'Distortion':'扭曲',
    'Dither':'抖动', 'Downsample':'降采样', 'Drag':'阻力', 'Draw':'绘制',
    'Duration':'持续时间', 'Dynamic':'动态', 'Edge':'边缘', 'Edges':'边缘',
    'Emission':'发射', 'Emitter':'发射器', 'Emitters':'发射器', 'Enable':'启用',
    'Enabled':'启用', 'End':'终点', 'Exposure':'曝光', 'Extent':'范围',
    'Falloff':'衰减', 'Feedback':'反馈', 'Field':'场', 'File':'文件',
    'Filter':'过滤', 'Filtering':'过滤', 'Focus':'对焦', 'Force':'力',
    'Format':'格式', 'Frame':'帧', 'Frames':'帧', 'Frequency':'频率',
    'Friction':'摩擦', 'Gain':'增益', 'Gamma':'伽马', 'Geometry':'几何体',
    'Global':'全局', 'Gravity':'重力', 'Grid':'网格', 'Group':'组', 'Groups':'组',
    'Height':'高度', 'Horizontal':'水平', 'Image':'图像', 'Index':'索引',
    'Indices':'索引', 'Input':'输入', 'Inputs':'输入', 'Intensity':'强度',
    'Interpolate':'插值', 'Interpolation':'插值', 'Invert':'反转',
    'Iterations':'迭代次数', 'Layer':'图层', 'Layers':'图层', 'Length':'长度',
    'Level':'级别', 'Life':'寿命', 'Light':'灯光', 'Lighting':'光照',
    'Limit':'限制', 'Line':'线条', 'Lines':'线条', 'Local':'局部', 'Lock':'锁定',
    'Loop':'循环', 'Map':'贴图', 'Mapping':'映射', 'Mask':'遮罩', 'Mass':'质量',
    'Material':'材质', 'Max':'最大', 'Maximum':'最大', 'Mesh':'网格',
    'Min':'最小', 'Minimum':'最小', 'Mode':'模式', 'Motion':'运动',
    'Multiplier':'乘数', 'Multiply':'相乘', 'Name':'名称', 'Near':'近',
    'Node':'节点', 'Nodes':'节点', 'Noise':'噪波', 'Normal':'法线', 'Normals':'法线',
    'Number':'数量', 'Offset':'偏移', 'Opacity':'不透明度', 'Orientation':'朝向',
    'Output':'输出', 'Override':'覆盖', 'Parent':'父级', 'Particle':'粒子',
    'Particles':'粒子', 'Pass':'通道', 'Path':'路径', 'Pattern':'图案',
    'Phase':'相位', 'Physics':'物理', 'Pivot':'轴心', 'Pixel':'像素', 'Pixels':'像素',
    'Plane':'平面', 'Point':'点', 'Points':'点', 'Position':'位置',
    'Power':'幂', 'Pressure':'压力', 'Quality':'质量', 'Radius':'半径',
    'Random':'随机', 'Randomness':'随机度', 'Range':'范围', 'Rate':'速率',
    'Ray':'光线', 'Reflection':'反射', 'Refraction':'折射', 'Render':'渲染',
    'Renderer':'渲染器', 'Repeat':'重复', 'Resolution':'分辨率', 'Rotation':'旋转',
    'Roughness':'粗糙度', 'Sample':'采样', 'Samples':'采样数', 'Saturation':'饱和度',
    'Scale':'缩放', 'Scatter':'散射', 'Screen':'屏幕', 'Seed':'随机种子',
    'Selected':'所选', 'Selection':'选择', 'Shadow':'阴影', 'Shape':'形状',
    'Sharpness':'锐度', 'Shift':'偏移', 'Simulation':'模拟', 'Size':'尺寸',
    'Smooth':'平滑', 'Smoothing':'平滑', 'Softness':'柔和度', 'Source':'源',
    'Spacing':'间距', 'Spawn':'生成', 'Specular':'镜面反射', 'Speed':'速度',
    'Sphere':'球体', 'Spline':'样条线', 'Spread':'扩散', 'Start':'起点',
    'Step':'步长', 'Stiffness':'刚度', 'Strength':'强度', 'Subdivisions':'细分数',
    'Substeps':'子步数', 'Surface':'表面', 'Target':'目标', 'Temperature':'温度',
    'Texture':'纹理', 'Threshold':'阈值', 'Time':'时间', 'Transform':'变换',
    'Transforms':'变换', 'Transparency':'透明度', 'Type':'类型',
    'Value':'值', 'Values':'值', 'Vector':'向量', 'Velocity':'速度',
    'Vertex':'顶点', 'Vertices':'顶点', 'Vertical':'垂直', 'Volume':'体积',
    'Weight':'权重', 'Width':'宽度', 'World':'世界', 'Zoom':'缩放',
    'Amount':'量', 'And':'与', 'and':'与', 'To':'至', 'to':'至', 'In':'在',
    'On':'在', 'Of':'的', 'Only':'仅', 'Per':'逐', 'Use':'使用', 'With':'带',
    'For':'用于', 'By':'按', 'From':'从', 'Without':'无', 'After':'之后',
    'Before':'之前', 'All':'全部', 'Each':'每个', 'No':'无', 'Not':'不',
}
WORDS.update({
    'Num':'数量', 'Clone':'克隆', 'Clones':'克隆', 'Cloning':'克隆', 'Show':'显示',
    'Colours':'颜色', 'Update':'更新', 'Fade':'淡化', 'Difference':'差值', 'Band':'频段',
    'EQ':'均衡器', 'Eye':'眼部', 'Sun':'太阳', 'Active':'启用', 'Hit':'命中',
    'Chromatic':'色差', 'Current':'当前', 'Write':'写入', 'Heading':'航向角',
    'Space':'空间', 'Ease':'缓动', 'Off':'关闭', 'Model':'模型', 'Rest':'静止',
    'Pitch':'俯仰角', 'Separation':'分离', 'Corner':'角点', 'Fixed':'固定',
    'Goal':'目标', 'Midtone':'中间调', 'Limits':'限制', 'Solver':'求解器',
    'Highlight':'高光', 'Param':'参数', 'Sponge':'海绵', 'Tracked':'已跟踪',
    'Low':'低', 'Change':'更改', 'Passes':'通道数', 'Iteration':'迭代', 'Cutoff':'截止',
    'Order':'顺序', 'Rotations':'旋转', 'Fill':'填充', 'Inner':'内部', 'Modulate':'调制',
    'Pose':'姿态', 'Previous':'上一', 'Rotate':'旋转', 'Bank':'横滚角', 'Levels':'级别',
    'Variation':'变化', 'Distribution':'分布', 'Sensor':'传感器', 'Composition':'合成',
    'Destination':'目标', 'First':'首个', 'Tangent':'切线', 'Flow':'流动', 'Fog':'雾',
    'Variance':'方差', 'Ghost':'重影', 'Location':'位置', 'Positions':'位置', 'New':'新',
    'Rect':'矩形', 'Rim':'轮廓', 'Visualise':'可视化', 'Send':'发送', 'Clean':'清理',
    'Gap':'间隙', 'Conversion':'转换', 'Composite':'合成', 'Confidence':'置信度',
    'Crop':'裁切', 'Delete':'删除', 'Lightmap':'光照贴图', 'Directional':'定向',
    'Follow':'跟随', 'Age':'年龄', 'Elongation':'延长', 'Error':'误差', 'Back':'后部',
    'Outer':'外部', 'Focal':'焦点', 'Stagger':'交错', 'Harden':'硬化', 'White':'白色',
    'Coeffs':'系数', 'Coefs':'系数', 'Incoming':'传入', 'Seconds':'秒', 'Silhouette':'轮廓',
    'Dome':'穹顶', 'Marker':'标记', 'Match':'匹配', 'Smoke':'烟雾', 'Velocities':'速度',
    'Pre':'预先', 'Trackable':'可跟踪对象', 'Subsurface':'次表面', 'Disc':'圆盘',
    'Wrap':'包裹', 'Factor':'系数', 'Characters':'字符', 'Objects':'对象', 'Solid':'实体',
    'Hi':'高', 'Mid':'中', 'Bone':'骨骼', 'Bottom':'底部', 'Breakup':'破碎', 'Cell':'单元',
    'Clear':'清除', 'Quantisation':'量化', 'Triangles':'三角形', 'Tolerance':'容差',
    'Fresnel':'菲涅耳', 'Restriction':'限制', 'Far':'远', 'Fix':'修正',
    'Tessellation':'细分', 'Easing':'缓动', 'Segments':'段数', 'Emit':'发射',
    'Facing':'朝向', 'Flame':'火焰', 'Floor':'地板', 'Reload':'重新加载',
    'Spectrum':'频谱', 'Suppression':'抑制', 'Movement':'移动', 'Seeking':'趋近',
    'Growth':'生长', 'Boxes':'盒体', 'Idle':'空闲', 'Black':'黑色', 'Lower':'下限',
    'Upper':'上限', 'Inherit':'继承', 'Initial':'初始', 'Minutes':'分钟',
    'Retrigger':'重新触发', 'Is':'是否', 'Latency':'延迟', 'Emissions':'发射',
    'Generated':'生成的', 'Memory':'内存', 'Required':'所需', 'Blocks':'块',
    'Spikes':'尖刺', 'Streak':'条带', 'Voxels':'体素', 'Optical':'光学',
    'Randomisation':'随机化', 'Recentre':'重新居中', 'Reset':'重置',
    'Detection':'检测', 'Thick':'厚', 'Top':'顶部', 'Transition':'过渡',
    'Absolute':'绝对', 'User':'用户', 'Actor':'演员', 'Last':'最后', 'Legacy':'旧版',
    'Scaling':'缩放', 'Scales':'缩放', 'Now':'立即', 'Behaviour':'行为', 'Blade':'叶片', 'Blades':'叶片',
    'Mip':'多级渐远', 'Bokeh':'焦外散景', 'in':'在', 'Bounciness':'弹性',
    'Brick':'砖块', 'Address':'地址', 'Brush':'笔刷', 'Relative':'相对',
    'Casts':'投射', 'Used':'使用的', 'Choose':'选择', 'Fit':'适配',
    'Contribution':'贡献', 'Overlap':'重叠', 'Inherits':'继承', 'Close':'关闭',
    'Voronoi':'沃罗诺伊', 'Lifetime':'寿命', 'Convex':'凸', 'Hull':'包络', 'Cube':'立方体',
    'Overlapping':'重叠', 'Button':'按钮', 'Dissipation':'耗散', 'Dual':'双',
    'Paraboloid':'抛物面', 'Properties':'属性', 'Front':'前部', 'Feature':'特征',
    'Num Clones':'克隆数量', 'Num Particles':'粒子数量', 'Num Points':'点数量',
    'Num Samples':'采样数', 'Colour Space':'色彩空间', 'Depth Of Field':'景深',
    'Field Of View':'视野角度', 'World Space':'世界空间', 'Local Space':'局部空间',
    'Screen Space':'屏幕空间', 'Rest Position':'静止位置', 'Rest Length':'静止长度',
    'Time Bars':'时间片段条', 'Colour Difference':'颜色差值',
})
WORDS.update({
    'Depths':'深度', 'Reduction':'减少', 'Collisions':'碰撞', 'Refresh':'刷新',
    'Grab':'抓取', 'Glossy':'光泽', 'Greyscale':'灰度', 'Interiors':'内部',
    'Transparencies':'透明度', 'Hatch':'排线', 'Hide':'隐藏', 'History':'历史',
    'Hold':'保持', 'Profile':'配置', 'Hours':'小时', 'Resizing':'调整尺寸',
    'Kaleidoscope':'万花筒', 'Down':'向下', 'Up':'向上', 'Letter':'字母',
    'Listen':'监听', 'Angles':'角度', 'Locked':'锁定', 'Looping':'循环',
    'Make':'设为', 'Unique':'唯一', 'Cameras':'摄像机', 'Seek':'定位',
    'Refine':'细化', 'Sprite':'精灵', 'Usage':'用量', 'Self':'自身', 'Null':'空对象',
    'Beats':'节拍', 'Hand':'手部', 'Side':'侧面', 'Outward':'向外', 'Palette':'调色板',
    'Viewport':'视口', 'Pyramid':'棱锥', 'Repetition':'重复', 'Record':'录制',
    'Recorded':'已录制', 'Reference':'参考', 'Replacement':'替换',
    'Materials':'材质', 'Skybox':'天空盒', 'Visibility':'可见性', 'When':'当',
    'Lost':'丢失', 'Retain':'保留', 'Over':'上方', 'Lobe':'波瓣', 'Second':'第二',
    'Shaft':'光束', 'Areas':'区域', 'Unshared':'不共享', 'Shrink':'收缩',
    'Amplification':'放大', 'Coherence':'相干性', 'Sorting':'排序', 'Tip':'尖端',
    'Tone':'色调', 'Main':'主要', 'Upsample':'升采样', 'Version':'版本', 'Word':'单词',
    'Aberration':'像差', 'Responding':'响应', 'Region':'区域', 'Nearest':'最近',
    'Drops':'丢弃', '1st':'第 1', '2nd':'第 2', 'Any':'任意', 'Apollonian':'阿波罗尼奥斯',
    'Masking':'遮罩', 'Elements':'元素', 'PostFX':'后期特效', 'Refracted':'折射',
    'Non':'非', 'Alphanumerics':'字母与数字', 'Opaque':'不透明', 'Spaces':'空格',
    'Unfilled':'未填充', 'latency':'延迟', 'only':'仅', 'suitable':'适用',
    'parenting':'父子关联', 'geometry':'几何体', 'Adjust':'调整', 'Avi':'AVI',
    'Springs':'弹簧', 'Grey':'灰色', 'Using':'使用', 'Blockiness':'块状程度',
    'Modules':'模块', 'Boyancy':'浮力', 'Broadcast':'广播', 'Class':'类别',
    'Emulation':'模拟', 'Stair':'阶梯', 'Entries':'条目', 'Disk':'磁盘',
    'Priority':'优先级', 'Cap':'封盖', 'Ends':'端点', 'Capturing':'采集',
    'Cause':'导致', 'Capacity':'容量', 'Check':'检查', 'Controllers':'控制器',
    'Best':'最佳', 'Choppy':'尖锐', 'Circle':'圆形', 'Zero':'零', 'Weighting':'加权',
    'Inclusion':'包含', 'Every':'每', 'Coating':'涂层', 'Likeliness':'概率',
    'Softening':'柔化', 'Parameter':'参数', 'Column':'列', 'Burn':'燃烧',
    'Heat':'热量', 'Compare':'比较', 'Id':'标识', 'Convergence':'收敛', 'Copy':'复制',
    'Crack':'裂纹', 'Creators':'创建器', 'Decimal':'小数', 'Decimals':'小数位数',
    'Denoising':'降噪', 'Dilation':'膨胀', 'Test':'测试', 'Derive':'推导',
    "Don't use":'不要使用', 'Dest':'目标', 'Coat':'涂层', 'Digit':'数字',
    'Disable':'禁用', 'Disort':'扭曲', 'Seams':'接缝', 'Display':'显示',
    'Images':'图像', 'Dof':'景深', 'Dynamics':'动力学', 'Bands':'频段',
    'Early':'提前', 'Evaluation':'求值', 'Opacities':'不透明度', 'Detect':'检测',
    'Stop':'停止', 'Editor':'编辑器', 'Interval':'间隔', 'Envmap':'环境贴图',
    'Epsilon':'微小量', 'Correction':'校正', 'Tolerence':'容差', 'Sequence':'序列',
    'stop':'停止', 'Degrees':'度', 'Coefficient':'系数', 'Fan':'扇形',
    'Interior':'内部', 'Beta':'测试版', 'movement':'移动', 'transition':'过渡',
    'noise':'噪波', 'reduction':'减少', 'Firefly':'萤火虫亮点', 'Flips':'翻转',
    'Shade':'着色', 'Flatten':'展平', 'Culling':'剔除', 'Bluriness':'模糊度',
    'Folding':'折叠', 'Full':'完整', 'Skips':'跳过', 'Incremental':'增量',
    'Filenames':'文件名', 'Generation':'生成', 'Geolocation':'地理位置',
    'Halftone':'半色调', 'Hard':'硬', 'Handles':'控制柄', 'Indicators':'指示器',
    'Hole':'孔洞', 'Sensitivity':'灵敏度', 'Improved':'改进', 'Accuracy':'精度',
    'Incidence':'入射', 'Initialisation':'初始化', 'Normalisation':'归一化',
    'Instant':'即时', 'Interoccular':'瞳距', 'Currently':'当前', 'Triggered':'已触发',
    'Inside':'内部', 'Page':'页', 'Justification':'对齐', 'Keep':'保持', 'Alive':'存活',
    'Caustic':'焦散', 'Paths':'路径', 'Disparity':'视差', 'Working':'工作',
    'Landmark':'特征点', 'Large':'大', 'Linear':'线性', 'Load':'加载',
    'External':'外部', 'Log':'日志', 'Lookat':'朝向目标', 'Slower':'较慢',
    'Maccormack':'麦科马克', 'MandelBulb':'曼德尔球', 'Manhattan':'曼哈顿',
    'Marble':'大理石', 'Detections':'检测结果', 'Element':'元素', 'Pct':'百分比',
    'Allocated':'已分配', 'Minimise':'最小化', 'Intersections':'相交',
    'Mipmap':'多级渐远纹理', 'Molecule':'分子', 'Structure':'结构', 'Names':'名称',
    'Network':'网络', 'Night':'夜间', 'Parameters':'参数', 'Normalised':'归一化',
    'Dilate':'膨胀', 'Ghosts':'重影', 'Hits':'命中数', 'Mirrors':'镜面',
    'Multisamples':'多重采样', 'Dissolve':'溶解', 'Offscreen':'离屏',
    'Days':'天', 'Omnidirectional':'全向', 'Optimise':'优化', 'Original':'原始',
    'Premultiplied':'预乘', 'Magnitude':'幅值', 'Magnitudes':'幅值',
    'Projections':'投影', 'Overscan':'过扫描', 'Overwrite':'覆盖', 'Own':'自身',
    'Packet':'数据包', 'Padding':'边距', 'Pan':'平移', 'Parallax':'视差',
    'Allocation':'分配', 'Penumbra':'半影', 'Perlin':'柏林', 'Perturbation':'扰动',
    'Phi':'方位角', 'Contraction':'收缩', 'Sidedness':'面朝向', 'Potential':'势能',
    'roll':'横滚', 'Predict':'预测', 'Prefiltering':'预过滤', 'Preview':'预览',
    'Dependence':'依赖', 'Pulse':'脉冲', 'Quat':'四元数', 'Julia':'朱利亚',
    'Radiance':'辐射亮度', 'Ramp':'渐变', 'Raymarch':'光线步进', 'Fields':'场',
    'Raytracing':'光线追踪', 'Settings':'设置', 'While':'期间', 'Refining':'细化',
    'Reflect':'反射', 'Rendering':'渲染', 'Positive':'正向', 'Repeating':'重复',
    'Instances':'实例', 'of':'的', 'Resample':'重采样', 'Rescale':'重新缩放',
    'Respawn':'重新生成', 'Restore':'恢复', 'Ridge':'脊线', 'Rings':'圆环',
    'Peak':'峰值', 'Bind':'绑定', 'Joints':'关节', 'Follows':'跟随', 'Ahead':'提前',
    'Rounding':'圆角', 'Rectangular':'矩形', 'Poly':'多边形', 'Anisotrophy':'各向异性',
    'Lobes':'波瓣', 'Scramble':'打乱', 'Seam':'接缝', 'Seen':'可见', 'Rays':'光线',
    'Segmentation':'分割', 'Item':'项', 'Shear':'错切', 'Shell':'壳层',
    'Shortest':'最短', 'Arc':'弧', 'Contributing':'贡献', 'Textures':'纹理',
    'Landmarks':'特征点', 'Fully':'完全', 'Guides':'参考线', 'Lineup':'排列',
    'Metrics':'度量', 'Offsets':'偏移', 'Matte':'遮片', 'Reflectance':'反射率',
    'Rigid':'刚性', 'Bodies':'物体', 'Performance':'性能', 'Major':'主', 'Minor':'次',
    'Single':'单一', 'Skeletal':'骨骼', 'Slowdown':'减速', 'Smoothen':'平滑',
    'Kernel':'核', 'Boundary':'边界', 'Sparseness':'稀疏度', 'Specify':'指定',
    'Anisotropy':'各向异性', 'Specularity':'镜面反射度', 'Spikiness':'尖刺度',
    'Spiral':'螺旋', 'Splat':'泼溅', 'Updates':'更新', 'Once':'一次',
    'Stereoscopic':'立体', 'Stick':'附着', 'Stickiness':'黏附性', 'Preset':'预设',
    'Azimuth':'方位角', 'Exponent':'指数', 'Elevation':'仰角', 'Switch':'切换',
    'Blobs':'斑块', 'Cursors':'光标', 'Cells':'单元', 'Temperatures':'温度',
    'Terminal':'终端', 'Theta':'极角', 'Tiling':'平铺', 'Modification':'修改',
    'Til':'直到', 'Translucency':'半透明度', 'Translucent':'半透明', 'Travel':'行进',
    'Triplanar':'三平面', 'Method':'方法', 'Progress':'进度', 'Degree':'度数',
    'Ignore':'忽略', 'Sign':'符号', 'Fake':'模拟', 'Geometric':'几何', 'Ratios':'比例',
    'Flooding':'泛洪', 'Locality':'局部性', 'Vectors':'向量', 'Sharp':'锐利',
    'Dimensions':'维度', 'IDs':'标识', 'Indexing':'索引', 'Undeformed':'未变形',
    'Value0':'值 0', 'Value1':'值 1', 'Value2':'值 2', 'Value3':'值 3',
    'Info':'信息', 'Vignette':'暗角', 'Visualisation':'可视化', 'Visualize':'可视化',
    'Targets':'目标', 'Confinement':'约束', 'Wipe':'擦除', 'Words':'单词',
    'Worley':'沃利', 'Xsens':'Xsens', 'Re-Emit':'重新发射',
    'Depth Of Field':'景深', 'Keep Alive':'保持存活', 'First Frame':'首帧',
    'Re-Jump While Active':'启用期间重新跳转',
})
TECHNICAL = PRODUCT_WORDS | {'X','Y','Z','W','R','G','B','A','U','V','F','H','P','AO','AOV','FOV','ONNX','CSG','IOR','CC','VR180','X0','X1','Y0','Y1','U1','V1','PN','SBS','CLIP','CRT','FSAA','HQ','IES','ISO','JSON','LED','VRAM','Realflow','LWO','k1','k2','k3','AVI','Xsens',
    'GPU','CPU','LWS','ASCII','UVs','UV','RGB','RGBA','HSB','HSV','sRGB','ACES',
    'JPEG','PNG','EXR','Bvh','BVH','HDRI','LDR','FPS','IP','TCP','UDP','USB','SMPTE',
    'HMD','API','DLL','SDK','MP4','H264','H265','SVT','GI','DOF','PBR','LOD','IK','ID',
    'Artnet','OptiTrack','Optitrack','Kinect','Ncam','NCAM','OpenXR','SteamVR','Fbx','VDB',
    'Hz','K','mm','cm','ms','mb','deg','float','string'}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--official', type=Path, required=True)
    parser.add_argument('--report', type=Path, required=True)
    parser.add_argument('--apply', action='store_true')
    args = parser.parse_args()
    project = Path(__file__).resolve().parents[2]
    if args.report.resolve().is_relative_to(project):
        raise ValueError('Review report must be external')
    path = project / 'translations' / 'parameters_zh.json'
    document = load(path)
    entries = document['translations']
    phrases = dict(TERMS)
    phrases.update(WORDS)
    phrases.update(entries)
    replacements = [(re.compile(r'(?<![A-Za-z0-9])'+re.escape(phrase)+r'(?![A-Za-z0-9])'), target)
                    for phrase, target in sorted(phrases.items(), key=lambda item:(-len(item[0]),item[0]))]
    missing = {}
    additions = {}
    words = Counter()
    for source in load(args.official)['labels']:
        if source in entries:
            continue
        value = source
        for pattern, target in replacements:
            value = pattern.sub(lambda _:target, value)
        unresolved = [word for word in re.findall(r'[A-Za-z][A-Za-z0-9]*', value) if word not in TECHNICAL]
        value = re.sub(r'(?<=[\u3400-\u9fff])\s+(?=[\u3400-\u9fff])','',value)
        if source.startswith(('Num ', 'Max Num ', 'Min Num ')):
            value = re.sub(r'^(最大|最小)?数量(.+)$', lambda match:(match[1] or '')+match[2]+'数量', value)
        if unresolved:
            missing[source] = {'draft':value, 'words':unresolved}
            words.update(unresolved)
        else:
            additions[source] = value
    if args.apply:
        entries.update(additions)
        atomic_json(path, document)
    atomic_json(args.report, {'additionCount':len(additions), 'missingCount':len(missing),
                             'additions':additions, 'missing':missing, 'words':words.most_common()})
    print({'additionCount':len(additions), 'missingCount':len(missing), 'unknownWords':len(words)})


if __name__ == '__main__':
    main()
