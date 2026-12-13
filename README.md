# CC18 八模块版 · 1.0.33 控制中心封面快速打开音乐 App

独立仓库 `SorenNing/cc18Shortened-version`，以软件源 1.0 的 79 文件快照为基线，不含已撤回的圆角滑块测试版。原核心仍由 `Vendor/baseline-*.deb` 提供。

## 1.0.33 控制中心封面快速打开音乐 App

在系统「设置 → 控制中心 → 空闲时打开的音乐 App」中选择已安装的 App，默认是「系统音乐」。只替换音乐模块**封面**的单击：无播放器会话时尝试打开所选 App；播放或暂停中仍按原逻辑返回当前播放器。锁屏、编辑、标题、展开手势和播放控件保留原行为。所选 App 不可用或媒体状态无法确认时走原逻辑。该设置不更改任何系统级默认 App。

## 1.0.32 修复 iOS 16 双卡状态栏收起与下拉右侧（信号/Wi-Fi/电池）下沉错位

针对上游闭源 `ControlCenter18.dylib` 在 `CCUIStatusBar -layoutSubviews`（`0x00008a4c`）未区分 iOS 大版本、无条件对 `_compactTrailingStatusBar.center.y` 叠加 `_verticalSecondaryServiceDelta * (1 - p)` 导致 iOS 16 双卡设备在控制中心刚下拉与收起后 ~3 秒内右侧状态栏整块下沉 `+23~25pt` 压住应用导航栏的问题，在不改动闭源核心二进制的前提下，于伴随库新增独立修复模块 `C18StatusBarFix.m`：

- **严格限定 iOS 16 + SpringBoard + `ControlCenter18.dylib` 启用态**（`C18SBIsIOS16SpringBoard` / `C18SBControlCenter18Enabled`）：通过 `NSProcessInfo.operatingSystemVersion.majorVersion == 16`、`com.apple.springboard`、`C18Shell` 及 `dlsym("C18TweakEnabled")`（回退读 `com.evgeniy558.controlcenter18/Enabled`）精准限定生效范围，iOS 17+ 与单卡设备（`_verticalSecondaryServiceDelta <= 0`）零干预；
- **精确同步转场进度并抵消多余下沉**（`C18SBStatusBarBatchHook` / `C18SBSlideUpBatchHook` / `C18SBStatusBarLayoutHook`）：在 `CCUIOverlayStatusBarPresentationProvider` 与 `CCUIOverlaySlideUpPresentationProvider` 的 `animationBatchForTransitionState:previousTransitionState:` 同步记录 `clampedPresentationProgress`，并在 `CCUIStatusBar -layoutSubviews` 结束后精确抵消 `delta * (1 - clamp(p, 0, 1))`；
- **动画块防残留位移保护**（`C18SBUndoCompactTrailingShift`）：在 `0x8a4c` 于 UIKit 动画块内修改 `compact.center` 后同步清理其额外附着的 `"position"` 伪动画，保留原生合法位移动画，确保下拉、收起与 3 秒交还宿主状态栏全程无缝对齐无跳变；
- **回归门禁**（`tools/test_status_bar_fix.py`、`tools/verify_delivery.py`）：新增 C 数值对消验证（72 组边界含 NaN/±inf/单双卡）、macOS QuartzCore 动画清理回归与双架构终包符号校验。

## 1.0.31 零画质变动 GPU / 合成器 / 主线程深度优化（根治录屏与滑屏掉帧、卡顿、发热）

针对 1.0.30 在开启录屏或常规交互时仍出现严重掉帧、卡顿与发热的问题，在不改动任何既有视觉效果（光影公式、亮暗边、阴影、30% 中性灰 / 10% 暖灰、Light + 12pt 高斯模糊、双套背景配方与 58 例 53,634,700 RGBA 像素逐字节一致）的前提下，彻底重构 `backboardd` GPU 模糊通道与主线程刷新热路径：

- **GPU / `backboardd` 合成器深度降耗（录屏双屏渲染压力骤降）**：
  - **暂停被遮蔽的原生 `MTMaterialView` / `UIVisualEffectView` `CABackdropLayer`**（`C18GlassHost.m` `C18GlassSetBackdropPaused`）：此前被 `blank` 0×0 蒙版隐藏的 ~25 个原生模块底材仍保持 `enabled = YES`，持续触发 `backboardd` 实时模糊与离屏 mask 合成（录屏时双倍执行）。现于加挂 `blank` 蒙版期间可逆置 `CABackdropLayer.enabled = NO`，恢复/卸载时原样还原，零像素变化直接消除 ~25–30 路无效 GPU 模糊与离屏渲染通道；
  - **同 Z 平面 Light 模糊共享组（`glassBackdropGroupName` / `C18GlassBackdropGroupFor`）**（`C18GlassView.h/.m`、`C18GlassHost.m`）：为互不重叠的网格模块（`C18GlassGrid.L0`）以及同一 `C18ConnectivityView` 内的平级圆钮/瓷砖（`C18GlassConn.%p`）通过安全签名校验的 `_setGroupName:` 共享底层 `UIBlurEffectStyleLight` 采样缓存，将全屏网格 ~20+ 次独立金属渲染通道冲刷与模糊合并为 1 次；展开模块、编辑拖动、菜单面板与编辑附件自动解绑/独立采样（`nil`），展开与拖动前主动 `C18GlassDetachGroupForModule`，杜绝跨层误采样；
  - **模块高斯层采样比例与生命周期优化**（`C18GaussianBackdrop.h`、`C18GlassView.m`）：对 `r = 12pt` 的 `_gaussianLayer` 将采样比例从 `0.50` 降至 Apple `CoreMaterial` / `UIBlurEffect` 标准 `0.25`（`@3x` 下仍达 0.75 px/pt、σ = 9px，高斯奈奎斯特误差 `< 10^-170`，肉眼零差异，单层像素量降 75%、高斯卷积采样量降 87.5%），并在隐藏/撤销态主动置 `enabled = NO`；
  - **零拷贝原生 BGRA 上传与缓存色域**（`C18GlassView.m` `C18CreateRGBA`）：利用亮边/暗边/阴影全为灰阶（`R == G == B`）的特性，在小端 ARM64 上改用原生 `kCGBitmapByteOrder32Little | kCGImageAlphaPremultipliedFirst`（字节布局完全相同）避免 CoreAnimation 上传前 CPU 通道重排，并 `dispatch_once` 复用 sRGB `CGColorSpaceRef`；`c18Install` / `c18Revoke` 释放预览 `CAShapeLayer` 路径内存。
- **主线程 CPU / 动画流畅度深度优化**：
  - **消除转场主线程同步光栅卡顿**（`C18GlassView.m`）：`followTransitionBounds:radius:` 在圆角变化 `< 0.5pt` 时直接复用现役 9-slice 零 CPU 重绘；`c18InstallCompact:` 已有现役光栅时改为后台 `C18RasterQueue` 异步构建紧凑光栅、不再每帧阻塞主线程；`C18SpecKey` 改用 `1/1024 pt` 整型量化键替代 `%.17g` 浮点格式化，消除相同尺寸兄弟模块的浮点抖动缓存穿透；
  - **消除录屏脉冲与高频布局风暴**（`C18GlassHost.m`、`C18GlassPillRadius.inc`、`C18GlassOptions.inc`、`C18GlassConnectivity.inc`）：新增 25ms 合并刷新 `C18GlassQueueCoalescedRefresh` 承接 `layoutSubviews` 与异步光栅就绪回调；修复 `C18PillApplyFocusRadius` 每次布局无条件 `[tile setNeedsLayout]` 的循环触发；跳过连接/媒体胶囊与活跃 CA 时钟填充蒙版的空事务提交；为 `C18GlassIvar` 增加 64 槽内联缓存，为 `C18GlassDedicatedMaterial` / `C18GlassWalk` / `C18GlassVisitEditAccessories` / `C18GlassVisitBrightnessOptions` 增加零拷贝叶子快路径与隐藏附件/未展开选项早退；非编辑态完全跳过 `C18GlassAlignEditHandle` 遍历；
  - **GPU 托管滑杆动画降频省电**（`C18GlassSlider.inc`、`C18SliderClock.inc`）：滑杆与白填充均由原生 CA GPU 时钟 120Hz 驱动时，落稳监测 `CADisplayLink` 通过 `preferredFrameRateRange` 降频至 20Hz 并跳过冗余逐帧同步提交，遇不支持动画/降级路径自动切回全帧率；`C18SliderNativeClockSync` 跳过无变化图层属性写回与空动画键集合分配。

## 1.0.30 零画质变动性能优化、iOS 16 全面适配与手电筒展开圆角修复

- **零画质变动性能 / 发热 / 流畅度优化**（58 例 53,634,700 RGBA 字节逐字节一致，冻结基准 SHA256 `741e0d24...` 不变）：
  - `C18SliderClock.inc` & `C18GlassPillRadius.inc`：为 12 个全局 `CALayer` 钩子增加无锁原子监听表过滤（`C18ClockLayerMaybeWatched`），控制中心关闭或非托管图层仅做 1 次 relaxed atomic 读取即放行，消除全 SpringBoard 高频 `objc_getAssociatedObject` 全局关联表锁竞争；
  - `C18GlassView.m`：`C18RenderEdges` 增加精确左右镜像复用，`C18RenderShadow` 增加上下对称 `erfc` 行复用、跳过空核行与 L1 友好行优先卷积（单轮光栅 SDF 降 87%、erfc 降 73%、exp 降 88%、pow 降 89%），`c18RefreshGeometry` 增加稳态 `_installedBounds` 零分配快返，`c18LayoutTints:radius:` 消除临时 `NSArray` 分配与冗余图层写入；
  - `C18GlassHost.m`、`C18HookRuntime.h`、`C18FiveConfig.m`、`C18GlassBackdrop.inc`：`C18GlassIs` 19 类静态指针缓存、`C18GlassGeometryAnimation` 零分配前缀匹配、签名校验改为栈缓冲零 `malloc/free`、稳态全屏背景 O(1) 验证缓存、非编辑态跳过 `c18Layout0` 冗余 `CATransaction` 事务。
- **iOS 16 系统适配（音量/亮度滑杆与全屏背景配方）**：
  - `C18GlassSlider.inc` & `C18GlassHost.m`：`C18SliderCurrentBackground` 过滤已被 CC18 `_C18SliderLegacyRestyle` 隐藏的 iOS 16 原生 `MRUContinuousSliderView._materialView`（`!background.hidden`），防止错误触发 `C18SliderBackgroundChanged` 导致 CC18 自建深色 35% 圆角底材从 50% 玻璃四角漏出；同滑杆存在双原生材质层时可逆抑制冗余层；补齐 `MediaControlsVolumeSliderView` 与 `MRUVolumeSlider` 识别/钩子；
  - `C18GlassBackdrop.inc`：`C18BackdropRecipeName` 兼容 iOS 16/17 的 `recipeName` / `layer.recipeName` / `_recipeName`，并接受 `@?` 与 `@` 两种 `scaleAdjustment:` 编码。
- **手电筒展开态（`CCUISteppedSliderView`）底部圆角错位修复**：
  - `C18GlassPillRadius.inc`、`C18GlassSlider.inc`、`C18GlassHost.m`：补齐 `CCUISteppedSliderView` 的 `setContinuousSliderCornerRadius:` 与布局钩子，在 `C18ButtonModuleView` 展开态与 `C18GlassWalk` 中同步调用 `C18PillUpdateSteppedSliderMasks`，对 `_stepBackgroundViews` 各档位视图加挂与 `C18GlassView` 完全同源（`2/3 pt` 内缩、`0.5 × shortSide` 真圆弧）的原生 `CALayer` 蒙版并升级裁剪子容器圆角，保留玻璃外缘亮暗边与投影不被裁切。

## 1.0.29 修复音量/亮度滑杆玻璃底座停留在原生 35% 圆角、收起与稳态露灰角

- **根因**：
  1. `setContinuousSliderCornerRadius:` 实际定义在 `CCUIContinuousSliderView` 而非父类 `CCUIBaseSliderView`，旧钩子未装上导致展开/收起时系统原生 35% 圆角未被拦截；
  2. 音量滑杆 `MRUContinuousSliderView` 背景材质为 `_materialView`（`binding.anchor`）而非 `_backgroundView`，旧代码未同步其圆角，且 `C18GlassView` 仍直接跟随 `anchor.layer.cornerRadius`（35%），导致玻璃底座 35% 与白填充 50% 半圆角错位、底部左右露灰角。
- **修复**：
  - `C18GlassPillRadius.inc` & `C18GlassSlider.inc`：将 `setContinuousSliderCornerRadius:`、布局与弹性钩子补齐至 `CCUIContinuousSliderView`，同时识别并同步 `MRUContinuousSliderView._materialView` 与 `binding.anchor`；
  - `C18SliderAnimation.h`、`C18GlassNativeClock.inc`、`C18SliderClock.inc`、`C18GlassHost.m`：为胶囊滑杆引入 `C18SliderAnimationCapsuleRadius` 与 `C18PillSliderCapsuleRadius`，将 `C18GlassView` 稳态与 120Hz 弹簧动画圆角统一锁死为 `0.5 × shortSide`（与白填充蒙版同公式），彻底杜绝任何一帧出现玻璃 35% vs 白填充 50% 的错位；
  - `tools/test_fill_mask_clock.py` 扩展至 8 组真实 macOS `QuartzCore` 弹簧场景，新增原生 `anchor.cornerRadius = 35%` 干扰下玻璃本体与白填充圆角差 `< 1e-3 pt` 断言。

## 1.0.28 亮度/音量滑杆白填充底部抖动与展开/收起错位根治（原生 CA 时钟蒙版）

- **根因**：1.0.27 的白填充仍使用 `CAShapeLayer` + `CADisplayLink` 读取 `presentationLayer` 逐帧重绘 `mask.path`，落后 `backboardd` 120Hz 渲染线程 1～2 帧：展开时底部白填充被切掉一截灰月牙、收起时残留放大态蒙版露出方角、快速拖动（100%→80%→94%→1%）时随 `fill.layer` 坐标上移导致底部脱离或 1% 消失。
- **彻底重构（`C18FillMaskAnimation.h`、`C18GlassPillRadius.inc`、`C18SliderClock.inc`、`C18GlassSlider.inc`）**：
  - 废除 `CAShapeLayer` 与 `CADisplayLink` 逐帧重写路径，改用纯 GPU 原生真圆弧 `CALayer`（`kCACornerCurveCircular` + `C18FillMaskBodyInset = 2/3 pt`）；
  - 复用 `C18SliderClock.inc` 已安装的 `CALayer` 钩子，在同一 `CATransaction` 中以线性叠加的 `additive = YES` 动画直接把参考轨道（同级 `anchor` 或跨父重挂后的 `fill.superview`）的 `bounds`/`position`/`0.5×shortSide` 圆角以及 `fill.layer` 的 `-position`/`+anchorPoint·bounds.size` 反向补偿镜像到 `maskLayer`，实现拖动、1%/95%、100% 弹性过拉回弹及展开/收起全场景 **120Hz 零相位滞后**；
  - 新增 `tools/test_fill_mask_clock.py` 在 macOS CI 真实 `QuartzCore`/`NSWindow` 合成器上实测 7 组弹簧场景（拖动、重叠流体弹簧、0%/1%、同级/父级展开收起、弹性回弹）均要求最大误差 `< 1e-3 pt`。

## 1.0.27 亮度/音量滑杆上下白填充边缘与继续上拉露出灰帽修复

- **问题 1（1% 底部与 95% 顶部白填充鼓出玻璃边缘）**：
  - 旧 `C18PillUpdateSliderFillMask` 使用 `[UIBezierPath bezierPathWithRoundedRect:cornerRadius:]`（iOS 连续方圆 squircle，45° 圆角明显外鼓）且未同步 `C18GlassView` 的 `C18BodyInset = 2/3 pt`（@3x 为 2px）内缩，导致 95% 顶部白填充左右宽出玻璃真圆弧约 14px、1% 底部白条冲出底部亮暗边。
  - **修复**：改用 CoreGraphics 真圆弧 `CGPathCreateWithRoundedRect` 并同步 `C18PillBodyInset = 2.0 / 3.0` 内缩（与 `C18GlassView` 玻璃体及 SDF 边缘 0.00px 对齐），同时保留按比例映射支持非均匀缩放。
- **问题 2（拉到 100% 继续上拉时顶部露出灰色空缺）**：
  - 弹性过拉时 `CCUIBaseSliderView` / `MRUContinuousSliderView` 拉伸的是滑杆背景轨道（`binding.anchor` / `backgroundView`）与 `valueIndicatorClippingView`，而 `slider.bounds` 保持静止；旧蒙版绑死 `slider.bounds`，把上拉拉伸出的 20px 白色填充顶帽截断。
  - **修复**：新增 `C18PillSliderReferenceView` 优先追踪 `binding.anchor`（回退 `C18SliderCurrentBackground` / `slider`），并在 `C18SliderClockSourceChanged`、`C18SliderSyncGeometry`、`C18SliderSpringObserver` 中同步刷新白填充蒙版及检测填充层在途动画；拉满继续上拉与松手回弹期间白填充与玻璃胶囊完全同步，浅/深双背景配方与边缘光影保持 1.0.26 不变。

## 1.0.26 深色模式原生 `colorMatrix` 暗部托底（仅调深色背景，浅色与光影不变）

- **问题**：深色模式下底层 App 为纯黑或极暗界面时，纯乘法 `0.30×` 会将背景压到 `RGB 0~2` 死黑，吞没外投影与右侧图标。
- **修复（`Resources/c18DarkBackdrop.materialrecipe`）**：
  - 仅将 `c18DarkBackdrop.materialrecipe` 的原生 `colorMatrix` 调整为线性托底 `m11 = m22 = m33 = 0.22`、`m15 = m25 = m35 = 0.16`（`blurRadius: 12.0`、`zoom: 0.04`，零叠加底色）；纯黑背景自动托底至约 `RGB 41` 深炭灰，纯白页面封顶约 `RGB 95` 不发白；
  - 浅色模式 `c18LightBackdrop.materialrecipe`（`0.38×`）与 1.0.25 边缘发光、暗边、阴影及全部其他模块代码逐字节保持不变。

## 1.0.25 浅/深色独立原生全屏背景 + 边缘发光/暗边/阴影加宽约 30%

- **浅/深模式独立原生全屏背景（`Resources/c18LightBackdrop.materialrecipe`、`Resources/c18DarkBackdrop.materialrecipe`、`C18GlassBackdrop.inc`）**：
  - 浅色模式：`c18LightBackdrop`（`blurRadius: 12.0`、`colorMatrix: 0.38×`、`zoom: 0.04`，零叠加底色）；
  - 深色模式：`c18DarkBackdrop`（`blurRadius: 12.0`、`colorMatrix: 0.30×`、`zoom: 0.04`，比浅色略暗一小档，零叠加底色）；
  - 创建期按当前外观自动选择配方，运行期切换深浅模式时在 `C18GlassEnsureShellBackdrop` 自动原地无重启切换。
- **边缘发光、暗边、阴影统一加宽约 30%（`C18GlassView.m`）**：
  - 边缘发光内侧过渡带由 `1.05×` 扩宽至 `1.35×`（保持 1.0.24 +50% 强度）；
  - 暗边外圈暗环由 `1px / 2px` 扩宽至 `1.4px / 2.8px`（`d <= 4`），内侧柔暗带宽度同步 +30%（`18 → 23.5`、`35 → 45.5`）；
  - 外投影与缩放预览阴影扩散半径由 `2.8pt` 提高至 `3.6pt`（保持 17pt 安全边距与 65 槽卷积核上限不越界）。
- 同步更新光栅逐字节回归基准与双配方打包校验。

## 1.0.24 边缘发光、暗边与阴影整体提高 50%（× 1.50）

- **边缘光影全面增强（`C18GlassView.m`）**：
  - 边缘发光 `glow` 强度在 1.0.23 基础上提高 **50%**（`1.30 * 1.40 * 1.50`）；
  - 暗边 `shade` 全部明暗环与内侧暗影统一提高 **50%**（`C18GlassClamp(a * 1.50, 0, 1)`）；
  - 外投影 `shadow` 与缩放预览阴影统一提高 **50%**（峰值由 `0.012` 提升至 `0.018`），预览边线同步提高 50%（`0.27 / 0.21`）。
- 同步更新 `test_glass_performance.py`、`test_glass.py`、`test_transition_raster.py` 逐字节光栅基准；保留 1.0.23 独立 `c18DarkBackdrop` 原生全屏背景、1.0.21 滑杆白色填充蒙版、连接/音乐最小横放全胶囊与 30% 中性灰 / 10% 暖灰。

## 1.0.23 绕开系统 `modulesBackground` 同名缓存，独立加载 `c18DarkBackdrop` 原生全屏背景

- **根因实证**：系统 `/System/Library/PrivateFrameworks/CoreMaterial.framework/modulesBackground.materialrecipe` 与 CC18 同名，iOS `CoreMaterial` 全局缓存优先命中系统自带配方，导致直接覆写 `Materials.bundle/modulesBackground.materialrecipe` 不生效。
- **彻底修复（`Resources/c18DarkBackdrop.materialrecipe`、`C18GlassBackdrop.inc`、`C18GlassHost.m`、`tools/package.py`）**：
  - 在 `Materials.bundle/` 新增全系统唯一不重名的 `c18DarkBackdrop.materialrecipe`（`bplist00` 二进制格式：`blurRadius: 12.0` + 原生 `colorMatrix` 乘性压暗 `0.38×`，零 `tinting` 叠加层），不再改动原版 `modulesBackground.materialrecipe`；
  - Hook `MTMaterialView +materialViewWithRecipeNamed:inBundle:options:initialWeighting:scaleAdjustment:`（按 ABI 精确核验 `@@:@@Qd@?` 且一次性安装），将 CC18 `Materials.bundle` 的 `"modulesBackground"` 直接重定向为 `"c18DarkBackdrop"`；
  - 在 `C18GlassRefreshModules` 增加存量兜底：若 `C18Shell._background` 提前以旧配方创建，使用 ARC 安全的 `object_setIvarWithStrongDefault` 原位切换为 `C18Material(@"c18DarkBackdrop", weighting)` 并完整镜像 `groupNameBase` / `zoomEnabled` / `weighting`。
- 保留 1.0.21 滑杆白色填充蒙版、连接/音乐最小横放全胶囊、30% 中性灰 / 10% 暖灰、光影公式及 1.0.18 原生 CA 弹簧同步。

## 1.0.22 全屏背景改用 iOS 17 原生 colorMatrix 乘性压暗 + 低模糊

- **全屏背景原生 CoreMaterial 配方重构（`Resources/modulesBackground.materialrecipe`、`tools/package.py`）**：
  - 移除 iOS 17 `CoreMaterial` 不生效的 `brightness` 与易失效/泛白的 `luminanceValues`，改用原版 `modules.materialrecipe` 同源的 iOS 17 原生 `colorMatrix` 乘性压暗（`m11 = m22 = m33 = 0.38`、`m44 = 1.0`、其余 `0`），将纯白背景自然压至约 `RGB 97`（38% 亮度）且彩色内容清澈不发灰；
  - 将 `blurRadius` 降至 `12.0`（保留 `zoom: 0.04`），隐约透出背后画面轮廓；无任何 `tinting` 叠加层或外挂遮罩；
  - 打包阶段序列化为与原版一致的 `bplist00` 二进制 plist 并在 `verify_delivery.py` 校验。
- 保留 1.0.21 滑杆白色填充外框胶囊蒙版、连接/音乐最小横放全胶囊、30% 中性灰 / 10% 暖灰、光影公式与 1.0.18 原生 CA 弹簧同步。

## 1.0.21 滑杆白填充满尺寸外框胶囊蒙版与全屏原生背景调参

- **修复亮度/音量白色填充圆角（`C18GlassPillRadius.inc` / `C18GlassSlider.inc`）**：不再给动态高度的 `valueIndicatorClippingView` 自身设置 `cornerRadius`（清零其自身圆角，保持水位线上沿始终平直），改用按滑杆完整外框（`短边 / 2` 真圆弧 `UIBezierPath`）映射到填充本地坐标系的 `CAShapeLayer` 蒙版进行裁剪，并在展开/收起帧循环中同步更新；低值（如 5%）自然裁为底部弓形不戳出外框，中间值（如 56%）上平下圆，满值贴合上下圆弧，且不裁切玻璃外侧阴影。
- **全屏背景原生 CoreMaterial 调参（`Resources/modulesBackground.materialrecipe`，无叠加底色）**：`blurRadius: 15`、`brightness: -0.20`、`luminanceAmount: 0.55`、`luminanceValues: [0.05, -0.05, 0.16, 0.20]`、`saturation: 1.0`、`zoom: 0.04`，进一步整体压暗约 40%+ 并压低亮色壁纸上限至 20%。
- 保留连接/音乐最小横放全胶囊（大块不动）、30% 中性灰 / 10% 暖灰、光影公式与 1.0.18 原生 CA 弹簧同步。

## 1.0.20 滑杆白填充与展开全胶囊、连接/音乐最小横放全胶囊与原生全屏调暗

- **亮度/音量滑杆紧凑态与展开态全胶囊 + 白色填充同步（`C18GlassPillRadius.inc` / `C18GlassSlider.inc` / `C18GlassHost.m`）**：解除展开态排除，覆盖 `CCUIBaseSliderView` 与 `MRUContinuousSliderView`（含展开态主滑杆及亮度展开副滑杆），同时对 `valueIndicatorClippingView` 及匹配子视图统一应用真圆形曲线（`kCACornerCurveCircular`）与 `短边 / 2` 圆角，解决底部白色填充扁平不贴合及展开态未变胶囊的问题；保留跨态展开/收起比例换算以兼容 1.0.18 原生 CA 弹簧时钟同步。
- **连接模块与音乐播放器仅最小横放全胶囊**：仅针对单行最小横放状态（`spanRows == 1 && spanColumns >= 2`，非展开），同步 `C18ConnectivityView._backgroundMaterial` 与 `C18NowPlayingView._material` / `_glowClip` 为 `短边 / 2` + `kCACornerCurveCircular`；`2×2` / `4×2` 大块保持原样不动。
- **全屏背景原生 CoreMaterial 材质调暗（`Resources/modulesBackground.materialrecipe`）**：不添加任何叠加底色或遮罩层，直接调整 CC18 原生 `modulesBackground.materialrecipe` 的 `materialFiltering`（`blurRadius: 34`、`brightness: -0.14`、`luminanceAmount: 0.45`、`luminanceValues: [0.24, -0.1, 0.55, 0.62]`、`saturation: 1.45`），降低穿透发白感并保持原生下拉手势权重插值。
- 保持 30% 中性灰 / 10% 暖灰、光影公式及既有交互不变；本版未改动音量数值逻辑。

## 1.0.19 全部单行/单列条形模块统一全圆角胶囊（短边 / 2）

- 新增 `C18GlassPillRadius.inc`：统一按形状规则将所有单行（`N×1`，如 2×1 / 3×1 / 4×1）与单列（`1×N`，如 1×2）条形模块圆角由原 `0.35 × 格宽` 升级为 `短边 / 2`（全圆角胶囊），涵盖任意 1×1 按钮拖拉为横条/竖条、系统已运行、专注模式、连通页 4×1 横条（飞行模式/热点/VPN）以及紧凑态亮度/音量滑杆（同步原生 `setContinuousSliderCornerRadius:` 使白色数值填充与玻璃外框一致）。
- 1×1 正圆按钮（原已为 `0.50`）、`≥2×2` 大卡片（播放器、Wi-Fi/蓝牙/蜂窝/隔空投送 2×2 卡片，原为 `0.20`）以及展开后的大滑杆/大面板保持原圆角不变；30% 中性灰 / 10% 暖灰、光影公式与 1.0.18 动画时钟同步不变。
- 新增 `tools/test_pill_radius.py` 校验多屏格宽下全形状圆角与幂等性及源码/ABI 守卫（非真机 UI 视觉验收，仍需实机复测）。

## 1.0.18 修复展开与收起退回原生深灰底材

- **精确阻尼弹簧圆角安全下界（`C18SliderAnimation.h`）**：将 1.0.17 过严的 `radiusMin - radiusInset < radiusMax - radiusMin`（假设 100% 无阻尼过冲，导致紧凑 ~22pt ↔ 展开 ~52.5pt 跨度翻倍的 `CASpringAnimation` 必被拒绝）替换为精确的阻尼谐振子全局下界计算（`C18SliderSpringRadiusSafe`，覆盖欠阻尼、临界阻尼、过阻尼及无阻尼），正常通过 CC18 展开/收起弹簧，同时继续拦截真正会跌破 `C18BodyInset` 的强欠阻尼或 `cumulative` 动画。
- **严格保留 CoreAnimation `additive` 端点校验（`C18SliderAnimation.h`）**：真实 macOS QuartzCore 已证实 `additive == YES` 且省略 `toValue` 不会默认按 0 插值，而是读取目标层模型值导致失配，因此保持仅接受带显式增量端点的 `additive` 动画，非 `additive` 动画省略 `toValue` 继续按模型值解析。
- **隔离 UIKit 动画块污染并消除待镜像键闪切（`C18SliderClock.inc` / `C18GlassSlider.inc` / `C18GlassNativeClock.inc`）**：在 `UIView` 弹簧动画块内触发的时钟同步、可见性提交与滑杆刷新统一包裹 `[UIView performWithoutAnimation:]`，避免 `C18GlassView` / `_material` / 颜色租约被附加重复隐式动画；`C18SliderClockAdded` 延迟可见性提交直至镜像完成，消除瞬时撤玻璃/恢复原生的抖动；模型基线比较加入 `1e-4` 容差避免浮点抖动误触发回退。
- **同步 `UIVisualEffectView` 内部背景子层（`C18GlassNativeClock.inc` / `C18GlassView.m`）**：镜像 `bounds` 与中心增量到 `_material.layer` 的等尺寸内部子层并弱引用记录清理，保证收起与展开双向的模糊背景与外框同步。
- **回归扩展**：`test_slider_animation.py` 与 macOS 真实 CA 时钟测试 `test_slider_clock_presentation.py` 均新增 CC18 实参弹簧展开/收起（`70×150 r=22 ↔ 150×360 r=52.5`，`additive` 显式零终点 `bounds.size` + 非 `additive` `cornerRadius` 弹簧 + 材质内部子层同步）用例；该测试仍非 iOS UIKit 真机发现或实机光栅验证，仍需设备复测。未改 30% 中性灰 / 10% 暖灰、光影公式、填充、图标或手势。

## 1.0.17 音量与亮度原生动画时间域同步

- 已发现的滑杆背景与玻璃置于同一真实父层；同级玻璃直接使用原生 model 终点、局部几何和 CA 本地时间参数。原生新增几何动画时，在同一次事务中为玻璃及实际 Light、高斯、两层叠色、亮暗边和阴影安装对应动画，不再逐帧把 native presentation 样本回写 glass model。观察器只管理生命周期与最终光栅，不参与播放动画。
- 尺寸和中心增量使用线性映射，保留 basic、spring、关键帧与 animation group 的时序；内挂纯色回退已继承位置和变换，不重复施加。真实光影沿用九宫格光栅，非整个角落图像任意拉伸。未改光影公式、灰色30%、暖灰10%、填充、图标或手势。
- 只为已发现背景层记录关联；所有 CALayer 钩子按方法编码核验、一次安装。源时钟改动同步更新；换键和移除只清插件对应动画。未捕获的动画、无法映射的表示、绝对动画期间基线改变和非法父链均交还原生，不用旧离散追赶伪装同步。
- 新增生产动画映射回归，以及 macOS NSWindow 上实际 CALayer presentation 时钟推进回归，运行生产镜像安装和实际内层布局；用一拍落后的离散回写作为负对照。无有效合成器时测试失败，不把零运动/静态样本当作通过。该测试不是 iOS UIKit 发现、原生滑杆白填充身份或真实光栅像素测试，仍须设备复测。

## 1.0.16 音量与亮度扩展转场坐标交接修复

- 展开/收起期间先验证同一有效的 model 或 presentation 样本：同父按 modelLayer 身份核对后直接复用原始局部几何，避免父层缩放被算两次；跨父才用四角拟合映射到目标父坐标，验证完成后才重挂现有玻璃层。
- 父链不一致、样本非有限或非仿射投影时隐藏插件玻璃、恢复原生材质；内部底板遇到额外 sublayerTransform 也退回原生。底色租约由“就绪且几何有效”决定，不再只等 readiness 事件；失效后恢复、重新有效后重新取得。
- 所有 slider-owned 底板（包含 inside 回退）只有一个几何写入者；generic shell sweep 不再抢先覆盖。布局钩子遇到当前背景 B 替代 A 时重新发现，只搜索新背景的子树，不再把仍存活的旧 A 选回来；正常包裹当前材质的 wrapper 不算换代。
- 新增纯 C 仿射映射回归，以及提取实际生产采样/对齐/颜色归属的 Foundation + QuartzCore 集成夹具（编译前 CI 门禁）；覆盖旋转、非等比缩放、剪切、非零 bounds 原点、坏样本、ready 不变时恢复和重新取得。Alpine 只能执行便携几何与交叉语法，原生夹具须在 macOS 执行。
- 没有改变灰色 30%、暖灰 10%、白色填充、手势或渲染参数。离线几何回归不是 UIKit 动画模拟；仍需真机确认不同父链和原生 fill/material 实际同步情况。

## 1.0.15 滑杆停稳后的绑定收尾

- 滑杆材质移出 slider 子树后，绑定是否保留改由弱 sliderOwner、selection 与 anchor 的双向归属、当前 shell/root/window、专用材质及 fill/glyph 排除检查决定；不再依赖动画计时或 display link 是否仍存活。
- 动画停稳后继续使用 model 几何，不为了保留绑定而常驻 display link；退出 root/window、模块/owner 释放、归属换代或材质变成前景时拒绝保留。控制中心结束时仍执行原有统一解绑。
- 删除冷灰蓝叠层的成员、创建、布局及退出路径（不只设为透明），保留中性灰 30%、暖灰 10%；填充、图标、手势和光栅参数不变。
- 原生材质跨 slider 复用时清理旧 selection 与动画集合，旧 slider 发现过期选择只丢弃本地引用，不拆除新 owner 的绑定。
- 新增提取实际生产归属谓词与清理保留函数的 Foundation 替身执行测试，覆盖停稳反复刷新、离窗、换绑及弱引用释放；不替代 UIKit 真机转场验证。

## 1.0.14 音量与亮度展开/收起转场修复

- 原生滑杆底板在展开、收起时被重挂到新父视图后，玻璃覆盖层同步移至当前锚点父视图，并继续按 presentation 几何对齐，避免旧紧凑态覆盖层留在原位形成错层。
- 中性灰由 25% 提高至 **30%**；冷灰蓝保持 20%、暖灰保持 10%，滤镜、填充、图标与手势不变。
- 已有绑定在转场重挂期间不被轨道发现流程提前拆除；清理保护限定当前 shell、同一窗口与有界动画观察期，退出控制中心不保留。
- 增加重挂保护源码回归。录屏显示分层错位，源码确认旧绑定在锚点换父节点时存在跟随及提前拆除缺口；缺少设备视图树，不能据此断言全部真机根因已覆盖，仍需安装复测。

## 1.0.13 改动范围：降低三种模块叠色

- 中性灰由 35% 降至 **25%**，冷灰蓝由 25% 降至 **20%**，暖灰由 15% 降至 **10%**；模糊、亮边、暗边、阴影、布局与性能路径不变。
- 保留 1.0.12 的把手位置和像素等效计算复用改动；真机观感、温度与流畅度仍需设备复测。

本次只调整三种叠色透明度并同步对应回归断言。

## 1.0.12 改动范围：把手位置与等效性能优化

- 冷灰蓝由 15% 提高到 **25%**（增加 10 个百分点），中性灰 35%、暖灰 15%、模糊与亮边/暗边/阴影参数不变。
- 音乐和连接整页模块的真实缩放把手按可见底板右下角对齐，保留原生角落内缩、大小、形状与 pan 控件；不再以包含底部空白的包装视图末端作为视觉位置。不移动删除按钮，不缩小原生触控区域。原生布局前交还坐标、布局后校正，退出或不满足条件时恢复。
- 性能改动仅允许计算/内存访问复用；不降采样比例、帧率、模糊层数或光影强度。具体回归证据见性能测试；离线逐像素一致不等于已验证设备温度或流畅度。

已纳入 1.0.12 版本；设备发热和交互效果仍须真机复测。

## 1.0.11 改动范围

- 所有已绑定 GlassPlatter 底板增加独立 `CABackdropLayer` 高斯层（半径 12、scale 0.5），保留 UIKit Light 材质回退；不向全屏背景、图标、文字或数值填充施加滤镜。私有层配置成功不等于设备已实际渲染。
- 所有模块统一屏蔽 `C18EditBorderView` 的独立 `_border` 绘制层，保留删除、缩放按钮及原生手势。播放器和运行时间的专用提前返回分支补接编辑配件；空内容系统 effect 底板只在这两个明确配件子树内处理。
- 亮度、音量和系统模块已加载的 `_background` / `_vc` / `_holder` 局部子树增加圆形专用底板与副滑杆筛选，不创建控制器、不遍历 SpringBoard 全窗口。保留选中色、图标、标签与交互。录屏麦克风没有设备视图树证据，只有满足局部结构筛选的实例可被覆盖，不能保证所有系统版本均命中。
- 仅真实无封面、可见的 `placeholderBackground` 使用普通合成中性灰（white 0.50、alpha 0.35），不改真实图片、封面总 alpha 或播放器外层材质；原生重新换样式前恢复基线，退出时可逆恢复。

以上为源码实现范围；回归、语法、签名与构建结果不代表 UIKit 真机视觉或交互验收。旧 1.0.10 安装包不包含本轮改动。

## GlassPlatter 外观

1.0.10 继续处理音乐收起与音量/亮度展开、收起边缘异常。上一版只等待结束几何稳定，且仍把旧圆角贴图拉伸到新圆角；本版在原生动画提交前启动滑杆跟随，检查 rotor/content/ScaledHost 父级几何动画，防止仅看底轨动画 key 时提前结束。转场光影改用当前半径、当前采样比例生成的小贴图，完整保留端部、阴影与150像素暗边衰减，不再把旧半径贴图强行拉成新半径，结束时复用同一光影而不跳回不同轮廓。

模块当前源码仅保留 **30% 中性灰（`white:0.40`）** + **10% 暖灰（`RGB(0.46,0.44,0.41)`）**，冷灰蓝叠层已删除。发光衰减宽度为前版 **1.05×**，发光强度在前版基础上再 **1.40×**（累计基准 **1.82×**）；暗边/阴影强度不变，全屏保持原生无叠层。

真实C光栅循环逐像素测试、严格语法及CI构建不等于设备动画/帧率验证；实时小贴图CPU开销与原生转场层实际覆盖仍须真机复测。

边缘与阴影移植自 [`ning682/GlassPlatter`](https://github.com/ning682/GlassPlatter)，改为适配 CC18 的多尺寸圆角矩形和有界位图缓存。许可和署名见 `GlassPlatter-LICENSE` 与 `GlassPlatter-NOTICE`。

## 仅保留的第三方模块

1. 蜂窝4/5G切换
2. 蜂窝管理（SIM 启停）
3. 双卡蜂窝数据切换
4. 清理角标
5. 注销
6. CC VPN
7. 系统开机计时
8. 实时 CPU

这是系统原生模块之外的八项，不是把整个控制中心缩成八个按钮。原生模块、四／五键布局、原有电源功能及其他既有行为保留。

## 删除方式

- 其余22个第三方 bundle 的目录、Info.plist、可执行文件、资源、RootHide 专属链接均从两份 `Vendor/baseline-*.deb` 里实际删除，不是仅隐藏或黑名单过滤。
- 删除帧率模块专用 `CADebugHelper`，保留蜂窝4/5G与SIM helper、原生核心及其共享依赖。
- 删除旧 companion 和过时电源 provider 输入文件，不保留含旧目录映射的备用可执行文件；使用当前源码新编译功能库。
- 清理四／五键名称映射及被删模块专属本地化覆盖。仅保留迁移所需的长度／摘要身份，用于移除旧布局记录和替换失效槽位，不包含被删模块的构造或动作代码。
- 原系统模块与保留八项的程序／资源不改；产品拥有的 SIM 版本字段同步为1.0，旧独立设置 bundle 已移除。
- `tools/retained_modules.py` 对输入和最终包要求第三方目录恰好八项；构建重新带入任何其他第三方 bundle 会失败。删除与保留审计见 `Vendor/retained-seven.json`，这里只含身份／路径／哈希记录，不含被删二进制。

四／五键原有能力限制保留：系统开机计时、CPU等实时统计卡片原来就不支持放进小圆槽，本版不擅自开放。这些模块仍以独立卡片保留。

## 仓库共存与安装

两个仓库共存不等于同时加载两套控制中心引擎。为避免冲突，安装包保持原包标识 `com.evgeniy558.controlcenter18`，新旧版覆盖替换，不可同时安装。版本1.0按用户要求重新编号，低于旧3.0-beta6；包管理器可能需要手动选择降级／替换。

新deb不会包含那22项；通过同包标识升级／替换时由dpkg移除旧包拥有且新版不再提供的文件。若相同模块由别的独立插件包另行安装，本项目不删除其他包拥有的文件。

## 构建及验收

仅 `workflow_dispatch`，`macos-latest`，push不自动构建。一次授权只触发一次，失败后不自动重跑。默认输出普通无根64版（var/jb）及RootHide 64e版（根Library/usr）。CI保留原有双架构编译、签名、核心代码区段不变校验，并加入八模块物理删除与旧槽迁移测试。

```sh
python3 tools/check_source.py
python3 tools/retained_modules.py
python3 tools/test_module_migration.py
python3 tools/test_settings.py
python3 tools/test_power_root.py
```

打包使用原来的Python ar/USTAR/XZ流程，不调用macOS ar。不会自动安装、注入、注销、上软件源或执行电源操作。构建／静态验收通过不代表iOS真机功能已验证。

主包署名为 Ning；保留模块的原作者元数据不被改写。

## 仅保留一个启用开关（最新要求）

系统「设置 → 控制中心」内追加「启用插件」开关及必要说明（1.0.33 起另有空闲音乐 App 选择项），直接读写原域`com.evgeniy558.controlcenter18`的`Enabled`并发布原prefs通知；默认关闭。不自动注销，不承诺无需手动注销即可完整热切换引擎。

独立插件设置页和PreferenceLoader入口已从两个Vendor中物理删除。本次继续实际删除保存预设、导入预设、日志浏览与分享、文档选择器及其处理源码，原`C18SettingsActions.h/.m`不再存在。改为只含两个偏好读写方法的`C18EnableControl.h/.m`。不保留隐藏页、跳转入口或仅禁用的动作代码。

原生App内访问、还原控制中心、控制中心引擎、四五键和八个保留模块不在删除范围。本次包版本 1.0.10，原版基线不动。

上一版用户反馈四项未显示并且设置App闪退。2026-11-21 20:50:52 的真实报告为NSRangeException：`-[__NSArrayM objectAtIndex:]: index 0 beyond bounds for empty array`，异常链包含系统`ControlCenterSettings`的`_identifierAtIndexPath:`（静态+0x36b0，调用objectAtIndex）及CCSupport的cell呈现。新增分组进入系统按模块行索引的路径，是需要移除的风险点。

本版完全删除旧PSSpecifier设置页、预设／日志和旧入口代码。启用开关直接接入`CCUISettingsListController`原始specifier列表：创建一个标准开关specifier和所属标准分组，发布回同一个`_specifiers`数组；不使用footer，不自绘行，不修改系统table dataSource/delegate或模块数组。新行通过独立动态控制器类隔离。2026-11-21 23:03两份真机崩溃显示旧section门控仍落入CCSupport无条件模块索引链；本次删除手工计数group／缓存section的识别，改用Preferences基类的`specifierAtIndexPath:`解析实际行，以`cellClass`是否属于真实`CCUISettingsListCell`识别模块。所有非模块原生行（不只是新增开关）直接由Preferences生成单元格；模块仅在对应标识数组实际有该行时走原CCSupport链。`_identifierAtIndexPath:`改为数组类型及非负行号／count校验后的安全读取，不再调用系统未检查的objectAtIndex实现。原生App内访问和还原的specifier、动作、读写目标不变。初始化和当前已显示页面均覆盖。

用户23:49截图仍无开关。进一步直接解析本机`ControlCenterSettings`的ObjC方法表：`_identifiersInSection:`在0x3580，真实编码为`@24@0:8Q16`，参数是`NSUInteger`；上一版却要求`q`，严格ABI门控必然提前返回，连原列表子类／init hook都未安装。本次只修正此处为`Q`及对应`NSUInteger`调用，并加入本机方法编码fixture、覆盖安装门控的CI回归，避免只测已安装后的行路由。原列表开关／空数组保护、八模块及删除范围保持不变。

用户随后真机确认新增启用开关显示且有效，但原“App内访问”行消失、其说明仍在。本轮保留动态子类的原系统`class`资源身份；原访问行存在时保持同一对象，缺失时仅在原访问分组后补一个标准PSSwitchCell，仍调用系统`allowedWithinApps:`／`setAllowedWithinApps:specifier:`，不写插件偏好、不重建整页。新增开关、还原、8模块及旧越界保护不变。包显示名仍为ControlCenter18；按本轮要求Author/Maintainer为Ning，Package改为com.ning.controlcenter18，通过Conflicts/Replaces/Provides替换旧ID，运行时旧偏好域保持兼容。未上源。

这是针对已确认启动阻断与越界路径及原生访问行回归的修正，不等同于已完成真机验证。双架构语法、Objective-C路由模型、物理删除与终包签名校验不能替代安装后的开关显示／运行态验证。构建时原库文件名`C18FourSettings`仅为同包替换兼容保留，内容只含一个原列表开关，旧四项类和行为不会打包。

## Sileo 包图标（原版 D）

选用原版 D「霓彩 18」，不采用 B 的背景色。仅在包内安装 `usr/share/icons/com.ning.controlcenter18*.png` 三档资源（512/256/128）；普通无根版带 `var/jb/` 前缀。打包时直接删除旧的大小写 `Icon/icon` 字段及其引用，只写一个指向新 D 图标的 `Icon:`，不保留旧图标回退。旧图标原为外部 URL，基线未携带单独的包图标图片文件。旧独立设置页、入口和专属图片已删除；本次不新增设置页、不更换控制中心模块图标、不改功能代码。源码同步不代表已构建、安装或上源。
