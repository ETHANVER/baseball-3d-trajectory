function app = PitchApp(look, p0)
% 以兩部攝影機重建棒球三維軌跡與進壘點的互動程式
% 在命令視窗輸入 PitchApp 開啟視窗；PitchApp('淺色') 為白底，適合列印與明亮的教室
% p0 為切換配色時沿用的輸入，一般不用給
if nargin < 1, look = '深色'; end
light = strcmp(look, '淺色');

%% 顏色與字型，每種顏色固定代表一件事
rgb  = @(s) sscanf(s, '#%2x%2x%2x', [1 3])/255;
% 依序為底色、面板、輸入格、線、文字、次要文字、球、攝影機一、攝影機二、好球、壞球
if light, css = {'#FFFFFF','#F1F4F1','#FFFFFF','#A9B4AE','#17211C','#4D5B54','#C9421F','#0072B2','#00836A','#B27400','#1F8A57'};
else,     css = {'#121715','#1B2320','#28332E','#46544D','#EEF2EC','#A6B3AC','#FF6A55','#29A6FF','#70E7FF','#F5C83B','#7BDCA6'}; end
pal = cellfun(rgb, css, 'UniformOutput',false);  [cBg, cPanel, cInput, cLine, cText, cSub, cBall] = pal{1:7};
cCam = pal(8:9);  mCam = {'o','s'};  cYes = pal{10};  cNo = pal{11};
% 立體圖的地面：草地、紅土、白線、格線、球路投影
if light, cGnd = {[.80 .88 .77], [.87 .76 .67], [1 1 1], [.68 .78 .66], [.42 .38 .34]};
else,     cGnd = {[.12 .20 .13], [.27 .18 .13], [.72 .75 .72], [.20 .29 .21], [.05 .08 .06]}; end
fontC = 'Microsoft JhengHei UI';  fontN = 'Bahnschrift';
[types, tval] = pitchTypes();
camNames = {'論文攝影機 1','論文攝影機 2','論文攝影機 3','論文攝影機 4','自訂'};
fpsList = [30 60 120 240 480];  yPlate = 0.4318;  nTab = 6;
film = fullfile(fileparts(mfilename('fullpath')), '影片');        % 3D 場景輸出的兩機影片

%% 目前狀態
R = [];  P = defaultInput();  page = 1;  fresh = false(1,nTab);  playing = false;  stopRun = false;
saved = cell(1,2);  h = struct();  ax = struct();  tNow = 0;

%% 視窗
scr = get(0,'ScreenSize');  w = min(1440, scr(3)-30);  ht = min(860, scr(4)-80);
fig = uifigure('Name','以兩部攝影機重建棒球三維軌跡與進壘點', 'Color',cBg, 'Visible','off', ...
    'Position',[max(10,(scr(3)-w)/2) max(40,(scr(4)-ht)/2) w ht], 'CloseRequestFcn',@onClose);
try if light, theme(fig,'light'); else, theme(fig,'dark'); end, catch, end
main = uigridlayout(fig, [2 3], 'ColumnWidth',{304,'1x',320}, 'RowHeight',{'1x',84}, 'Padding',0, ...
    'RowSpacing',0, 'ColumnSpacing',0, 'BackgroundColor',cBg);

%% 左側參數
left = uigridlayout(main, [1 2], 'ColumnWidth',{92,'1x'}, 'RowSpacing',2, 'ColumnSpacing',8, ...
    'Padding',[16 6 14 4], 'Scrollable','on', 'BackgroundColor',cPanel);
left.Layout.Row = [1 2];  left.Layout.Column = 1;  row = 0;
u.demo = pick('展示情境', {'標準','壓線球','兩機差 4 ms，未求','兩機差 4 ms，一起求','兩機夾角 10 度'}, @onDemo);
heading('投球', cText);
u.type = pick('球種', [types {'自訂'}], @onType);
u.kmh  = nums('球速 km/h', [80 170], P.kmh, '%.1f', @onCoef);
u.c    = nums('係數 D、S、L', [0.1 0.6; -0.4 0.4; -0.4 0.4], P.c, '%.2f', @onCoef);
u.x0   = nums('出手 x、y、z m', [-1.5 1.5; 15.5 17.5; 0.3 2.3], P.x0, '%.2f', @recalc);
u.tar  = nums('目標 x、z cm', [-100 100; 0 180], 100*P.target, '%.1f', @recalc);
for k = 1:2
    heading(['攝影機' char('一' + (k-1)*('二'-'一'))], cCam{k});
    [u.cam(k), u.aim(k)] = camPick(k);
    u.C(k,:)   = nums('位置 x、y、z m', [-130 130; -40 130; 0.3 40], P.cam(k).C, '%.2f', @(~,~) onCam(k));
    u.ang(k,:) = nums('水平角、俯角', [-360 360; -89 89], [P.cam(k).yaw P.cam(k).pitch], '%.2f', @(~,~) onCam(k));
    u.f(k,:)   = nums('焦距 fx、fy', [300 20000; 300 20000], P.cam(k).f, '%.0f', @(~,~) onCam(k));
end
heading('影像條件', cText);
u.fps  = pick('每秒張數', compose('%d', fpsList), @recalc);  u.fps.Value = '120';
u.px   = nums('影像雜訊 像素', [0 5], P.px, '%.2f', @recalc);
u.dt   = nums('兩機時間差 ms', [-30 30], P.dt, '%.2f', @recalc);
row = row + 1;
u.sync = uicheckbox(left, 'Text','一起求時間差', 'FontColor',cText, 'FontName',fontC, 'ValueChangedFcn',@recalc);
u.sync.Layout.Row = row;  u.sync.Layout.Column = 2;
u.miss = nums('遺失影像 %', [0 70], P.miss, '%.0f', @recalc);
u.seed = nums('亂數種子', [1 999999], P.seed, '%.0f', @recalc);
heading('判定', cText);
u.hgt  = nums('打者身高 cm', [140 210], 100*P.height, '%.0f', @recalc);
u.yp   = pick('量測平面', {'本壘板中間','本壘板前緣'}, @recalc);
row = row + 1;
kb = uigridlayout(left, [1 3], 'ColumnWidth',{'1.6x','1x','1x'}, 'Padding',0, 'ColumnSpacing',6, 'BackgroundColor',cPanel);
kb.Layout.Row = row;  kb.Layout.Column = [1 2];
u.calc = key(kb, '計算', @recalc);  set(u.calc, 'BackgroundColor',cBall, 'FontColor',cBg, 'FontWeight','bold');
u.next = key(kb, '換雜訊', @onSeed);  u.reset = key(kb, '重設', @onReset);
row = row + 1;
u.msg = label(left, '', cYes, 13);  set(u.msg, 'WordWrap','on', 'VerticalAlignment','top');
u.msg.Layout.Row = row;  u.msg.Layout.Column = [1 2];
left.RowHeight = [repmat({22}, 1, row-2) {28 48}];

%% 中間：分頁
mid = uigridlayout(main, [2 1], 'RowHeight',{30,'1x'}, 'Padding',[18 8 12 8], 'RowSpacing',6, 'BackgroundColor',cBg);
mid.Layout.Row = 1;  mid.Layout.Column = 2;
bar = uigridlayout(mid, [1 nTab+2], 'ColumnWidth',{72,72,72,72,96,72,'1x',84}, 'Padding',0, 'ColumnSpacing',4, 'BackgroundColor',cBg);
tabName = {'球路','影像','求解','比較','影片找球','說明'};
for k = 1:nTab
    tb(k) = key(bar, tabName{k}, @(~,~) showTab(k)); %#ok<AGROW>
    pg(k) = uigridlayout(mid, [1 1], 'Padding',0, 'RowSpacing',6, 'ColumnSpacing',10, 'BackgroundColor',cBg, 'Visible','off'); %#ok<AGROW>
    pg(k).Layout.Row = 2;
end
h.look = key(bar, [char('深'*light+'淺'*~light) '色畫面'], @onLook);  h.look.Layout.Column = nTab+2;
buildPath();

%% 右側：進壘窗、邊緣放大鏡、判定
right = uigridlayout(main, [7 2], 'RowHeight',{26,'1x',22,170,46,24,24}, 'ColumnWidth',{104,'1x'}, 'Padding',[8 8 18 8], ...
    'RowSpacing',4, 'BackgroundColor',cBg);
right.Layout.Row = 1;  right.Layout.Column = 3;
put(label(right, '進壘窗（捕手視角）', cText, 15), 1, [1 2]);
ax.zone = axesIn(right, 2, [1 2]);  set(ax.zone, 'Color',cBg, 'DataAspectRatio',[1 1 1], 'XTick',-40:20:40, 'YTick',0:20:180);
h.lens = label(right, '', cSub, 12);  put(h.lens, 3, [1 2]);
ax.lens = axesIn(right, 4, [1 2]);  set(ax.lens, 'Color',cBg, 'XTick',[], 'YTick',[], 'Box','on', 'XColor',cSub, 'YColor',cSub);
h.call = label(right, '', cBg, 21);  set(h.call, 'HorizontalAlignment','center', 'FontWeight','bold', 'FontName',fontC);  put(h.call, 5, 1);
h.margin = label(right, '', cText, 18);  h.margin.HorizontalAlignment = 'right';  put(h.margin, 5, 2);
h.two = label(right, '', cSub, 13);  h.two.HorizontalAlignment = 'right';  put(h.two, 6, [1 2]);
h.err = label(right, '', cSub, 13);  h.err.HorizontalAlignment = 'right';  put(h.err, 7, [1 2]);

%% 下方數值列
foot = uigridlayout(main, [2 8], 'RowHeight',{20,'1x'}, 'ColumnWidth',{'1x','1.35x','1.35x','1.25x','0.8x','0.6x','0.7x','0.9x'}, ...
    'Padding',[18 8 18 8], 'RowSpacing',0, 'ColumnSpacing',8, 'BackgroundColor',cPanel);
foot.Layout.Row = 2;  foot.Layout.Column = [2 3];
names = {'進壘球速 km/h','進壘 x、z cm','標準差 x、z cm','時間差 ms','條件數','迭代','影像點','計算時間 ms'};
for k = 1:8
    put(label(foot, names{k}, cSub, 12), 1, k);
    h.val(k) = label(foot, '', cText, 20);  put(h.val(k), 2, k);
end

if nargin > 1, setInput(p0); end
showTab(1);
recalc();
fig.Visible = 'on';
if nargout
    app = struct('fig',fig, 'u',u, 'show',@showTab, 'calc',@recalc, 'state',@getR, 'vals',h.val, 'call',h.call, ...
        'mc',@runMany, 'sweep',@(k) doSweep(k), 'store',@storeAs, 'play',@onPlay, 'time',@setTime, 'handles',@getH, 'film',@runFilm, 'demo',@onDemo);
end

%% ---------------- 建立元件 ----------------
    function q = label(parent, str, c, sz)
        q = uilabel(parent, 'Text',str, 'FontColor',c, 'FontSize',sz, 'FontName',fontN);
    end

    function put(q, r, c)
        q.Layout.Row = r;  q.Layout.Column = c;
    end

    function heading(str, c)
        row = row + 1;
        q = label(left, str, c, 14);  set(q, 'FontWeight','bold', 'FontName',fontC, 'VerticalAlignment','bottom');  put(q, row, [1 2]);
    end

    function q = key(parent, str, cb)
        q = uibutton(parent, 'Text',str, 'ButtonPushedFcn',cb, 'BackgroundColor',cInput, 'FontColor',cText, 'FontName',fontC, 'FontSize',13);
    end

    function q = pick(str, items, cb)
        row = row + 1;  put(label(left, str, cSub, 12), row, 1);
        q = drop(left, items, cb);  put(q, row, 2);
    end

    function q = drop(parent, items, cb)
        q = uidropdown(parent, 'Items',items, 'ValueChangedFcn',cb, 'BackgroundColor',cInput, 'FontColor',cText, 'FontName',fontC, 'FontSize',12);
    end

    function [q, b] = camPick(i)
        row = row + 1;
        g = uigridlayout(left, [1 2], 'ColumnWidth',{'1x',84}, 'Padding',0, 'ColumnSpacing',6, 'BackgroundColor',cPanel);
        put(g, row, [1 2]);
        q = drop(g, camNames, @(~,~) onCamPick(i));  q.Value = camNames{i};
        b = key(g, '對準球路', @(~,~) onAim(i));
    end

    function q = nums(str, lim, val, fmt, cb)
        row = row + 1;  put(label(left, str, cSub, 12), row, 1);
        n = numel(val);
        g = uigridlayout(left, [1 n], 'Padding',0, 'ColumnSpacing',4, 'BackgroundColor',cPanel);  put(g, row, 2);
        for i = n:-1:1
            q(i) = uieditfield(g, 'numeric', 'Limits',lim(i,:), 'Value',val(i), 'ValueDisplayFormat',fmt, 'ValueChangedFcn',cb, ...
                'BackgroundColor',cInput, 'FontColor',cText, 'FontName',fontN, 'FontSize',12, 'Tooltip',sprintf('%g 到 %g', lim(i,:)));
            q(i).Layout.Row = 1;  q(i).Layout.Column = i;
        end
    end

    function a = axesIn(parent, r, c)
        a = uiaxes(parent, 'Toolbar',[], 'NextPlot','add', 'Box','off', 'Color',cBg, 'XColor',cSub, 'YColor',cSub, 'XGrid','off', ...
            'YGrid','off', 'FontName',fontN, 'FontSize',12, 'LineWidth',0.8, 'TickDir','out');
        put(a, r, c);  disableDefaultInteractivity(a);
    end

    function name(a, x, y, t)
        xlabel(a, x, 'FontName',fontN, 'Color',cSub);  ylabel(a, y, 'FontName',fontN, 'Color',cSub);
        if nargin > 3, title(a, t, 'FontName',fontC, 'Color',cText, 'FontWeight','normal', 'FontSize',13); end
    end

    function legendIn(a, H, loc, dir)
        if nargin < 4, dir = 'vertical'; end
        legend(a, H, 'Location',loc, 'Orientation',dir, 'TextColor',cText, 'Color',cPanel, 'EdgeColor',cLine, 'FontName',fontC, 'FontSize',11, 'AutoUpdate','off');
    end

    function clear1(a)
        % 隱藏的圖形不在 a.Children 裡，要用 allchild 才刪得到；標題與座標軸名稱保留
        q = allchild(a);  keep = [a.Title a.XLabel a.YLabel a.ZLabel];
        for i = 1:numel(q), if ~any(q(i) == keep), delete(q(i)); end, end
        legend(a,'off');
    end

%% ---------------- 輸入 ----------------
    function onType(~, ~)
        i = find(strcmp(u.type.Value, types));
        if ~isempty(i), u.kmh.Value = tval(i,1);  for j = 1:3, u.c(j).Value = tval(i,j+1); end, end
        recalc();
    end

    function onDemo(varargin)
        % 從預設值改幾個欄位，現場展示時一次切換
        k = find(strcmp(u.demo.Value, u.demo.Items));  setDefault();
        switch k
            case 2, u.tar(1).Value = 24.9;
            case 3, u.dt.Value = 4;
            case 4, u.dt.Value = 4;  u.sync.Value = true;
            case 5, u.cam(2).Value = camNames{5};  setCam(2, swingCam(thesisCam(1), thesisCam(2), 10));
        end
        recalc();
    end

    function onCoef(~, ~)
        v = [u.kmh.Value u.c.Value];  i = find(max(abs(tval - v), [], 2) < 1e-9, 1);
        if isempty(i), u.type.Value = '自訂'; else, u.type.Value = types{i}; end
        recalc();
    end

    function setCam(i, c)
        for j = 1:3, u.C(i,j).Value = c.C(j); end
        u.ang(i,1).Value = c.yaw;  u.ang(i,2).Value = c.pitch;
        for j = 1:2, u.f(i,j).Value = c.f(j); end
    end

    function onCamPick(i)
        j = find(strcmp(u.cam(i).Value, camNames));
        if j < 5, setCam(i, thesisCam(j)); end
        recalc();
    end

    function onCam(i)
        u.cam(i).Value = camNames{5};  recalc();
    end

    function onAim(i)
        [yaw, pitch] = aimAngles([u.C(i,:).Value], [0 8.5 1.2]);
        u.ang(i,1).Value = yaw;  u.ang(i,2).Value = pitch;  onCam(i);
    end

    function onSeed(~, ~)
        u.seed.Value = mod(u.seed.Value, 999999) + 1;  recalc();
    end

    function onReset(~, ~)
        saved = cell(1,2);  u.demo.Value = u.demo.Items{1};  setDefault();  recalc();
    end

    function setDefault()
        d = defaultInput();
        u.type.Value = types{1};  u.kmh.Value = d.kmh;  u.fps.Value = '120';  u.px.Value = d.px;  u.dt.Value = 0;  u.sync.Value = false;
        for j = 1:3, u.c(j).Value = d.c(j);  u.x0(j).Value = d.x0(j); end
        u.tar(1).Value = 100*d.target(1);  u.tar(2).Value = 100*d.target(2);  u.miss.Value = 0;  u.seed.Value = 1;
        u.hgt.Value = 180;  u.yp.Value = u.yp.Items{1};
        for j = 1:2, u.cam(j).Value = camNames{j};  setCam(j, d.cam(j)); end
    end

    function setInput(p)
        % 把整組輸入寫回左側欄位
        u.kmh.Value = p.kmh;  u.fps.Value = sprintf('%d', p.fps);  u.px.Value = p.px;  u.dt.Value = p.dt;  u.sync.Value = p.sync;  u.miss.Value = p.miss;  u.seed.Value = p.seed;
        u.hgt.Value = 100*p.height;  u.yp.Value = u.yp.Items{1 + (p.yp > 0.3)};  u.tar(1).Value = 100*p.target(1);  u.tar(2).Value = 100*p.target(2);
        for j = 1:3, u.c(j).Value = p.c(j);  u.x0(j).Value = p.x0(j); end
        for j = 1:2, setCam(j, p.cam(j));  u.cam(j).Value = p.camName{j}; end
        u.type.Value = p.type;
    end

    function onLook(~, ~)
        p = readInput();  p.camName = {u.cam.Value};  p.type = u.type.Value;  k = page;  onClose();  q = {'淺色','深色'};  A = PitchApp(q{1+light}, p);  A.show(k);
    end

    function q = getR(), q = R; end
    function q = getH(), q = h; end

    function p = readInput()
        for j = 2:-1:1
            c(j) = makeCamera([u.C(j,:).Value], u.ang(j,1).Value, u.ang(j,2).Value, [u.f(j,:).Value]);
        end
        yp = yPlate;  if strcmp(u.yp.Value, u.yp.Items{1}), yp = yPlate/2; end
        p = struct('kmh',u.kmh.Value, 'c',[u.c.Value], 'x0',[u.x0.Value], 'target',[u.tar.Value]/100, 'cam',c, ...
            'fps',str2double(u.fps.Value), 'px',u.px.Value, 'dt',u.dt.Value, 'miss',u.miss.Value, 'seed',round(u.seed.Value), ...
            'sync',u.sync.Value, 'height',u.hgt.Value/100, 'yp',yp);
    end

%% ---------------- 計算 ----------------
    function recalc(varargin)
        playing = false;  stopRun = true;  q = readInput();
        try
            t0 = tic;  r = runCase(q);  r.ms = 1000*toc(t0);
        catch err
            say(['無法計算：' advice(err.message)], cBall);
            set([h.val h.margin], 'FontColor',cSub);              % 保留上一次結果並變暗
            return
        end
        P = q;  R = r;  tNow = R.t;  fresh(:) = false;
        set([h.val h.margin], 'FontColor',cText);  say('', cYes);
        showNumbers();  drawZone();  refresh();
        a = viewAngle(P.cam(1), P.cam(2));
        if P.sync && 1000*R.dtSd > 1
            say(sprintf('這組機位難以決定時間差（標準差 %.1f ms），請改用夾角較小的機位。', 1000*R.dtSd), cYes);
        elseif ~P.sync && P.dt ~= 0
            say('兩機不同步時，請勾選「一起求時間差」，否則進壘點會有偏差。', cYes);
        elseif min(a, 180-a) < 8 && a < 90
            say(sprintf('兩機夾角只有 %.0f 度，進壘誤差會放大。', a), cYes);
        end
    end

    function s = advice(s)
        if contains(s, '太少'), s = [s '。請調整攝影機方向、焦距或每秒張數。'];
        elseif contains(s, '正定'), s = [s '。請增加影像點或移動攝影機。'];
        else, s = [s '。']; end
    end

    function say(s, c)
        u.msg.Text = s;  u.msg.FontColor = c;
    end

    function showNumbers()
        X = 100*R.X;  sd = 100*R.sd;
        if P.sync, s = sprintf('%.2f ± %.2f', 1000*R.fit.dt, 1000*R.dtSd); else, s = '未求'; end
        v = {sprintf('%.1f', 3.6*norm(R.v)), sprintf('%.2f   %.2f', X(1), X(3)), sprintf('%.2f   %.2f', sd), s, ...
            sprintf('%.1f', R.fit.cond), sprintf('%d', R.fit.it), sprintf('%d', R.fit.m/2), sprintf('%.0f', R.ms)};
        for i = 1:8, h.val(i).Text = v{i}; end
        col = {cNo, cText, cYes};  str = {'壞球','無法分辨','好球'};
        set(h.call, 'Text',str{R.call+2}, 'BackgroundColor',col{R.call+2}, 'FontSize',21 - 3*(R.call == 0));
        if R.m >= 0, s = '壓線'; else, s = '離邊緣'; end
        h.margin.Text = sprintf('%s %.2f cm', s, 100*abs(R.m));
        h.two.Text = sprintf('2 倍標準差 %.2f cm', 200*R.s);
        d = 100*(R.X - R.trueX);
        h.err.Text = sprintf('與模擬真值差　x %.2f　z %.2f cm', d(1), d(3));
    end

%% ---------------- 進壘窗與放大鏡 ----------------
    function drawZone()
        a = ax.zone;  clear1(a);  hw = 100*yPlate/2;  lo = 27*P.height;  hi = 53.5*P.height;  Rb = 3.66;  X = 100*R.X;
        q = linspace(0, 2*pi, 73);  T = 100*R.trueX;
        patch(a, hw*[-1 1 1 -1], [lo lo hi hi], cYes, 'FaceAlpha',0.05, 'EdgeColor',cYes, 'LineWidth',2);
        plot(a, [-hw hw], [0 0], '-', 'Color',cSub, 'LineWidth',3);       % 本壘板寬
        patch(a, X(1)+Rb*cos(q), X(3)+Rb*sin(q), cBall, 'EdgeColor','none');
        plot(a, T(1)+Rb*cos(q), T(3)+Rb*sin(q), '--', 'Color',cText, 'LineWidth',1);
        for i = 1:2
            if ~isempty(saved{i})
                Y = 100*saved{i}.X;  plot(a, Y(1)+Rb*cos(q), Y(3)+Rb*sin(q), '-', 'Color',cSub, 'LineWidth',1.2);
                text(a, Y(1), Y(3)+Rb+3, char('甲'*(i==1)+'乙'*(i==2)), 'Color',cSub, 'FontName',fontC, 'HorizontalAlignment','center');
            end
        end
        text(a, -hw, hi+4, sprintf('%.1f cm', hi), 'Color',cSub, 'FontName',fontN, 'FontSize',11);
        text(a, -hw, lo-4, sprintf('%.1f cm', lo), 'Color',cSub, 'FontName',fontN, 'FontSize',11);
        lx = max(45, abs(X(1))+8);  a.XLim = [-lx lx];  a.YLim = [min(0, X(3)-6)-3 max(hi+12, X(3)+8)];
        E = X([1 3]) - Rb*R.dir;                                  % 球面最靠近好球帶的一點
        plot(a, E(1)+[-4 4 4 -4 -4], E(2)+2.25*[-1 -1 1 1 -1], '-', 'Color',cText, 'LineWidth',0.8);
        b = ax.lens;  clear1(b);
        patch(b, hw*[-1 1 1 -1], [lo lo hi hi], cYes, 'FaceAlpha',0.10, 'EdgeColor',cYes, 'LineWidth',2);
        patch(b, X(1)+Rb*cos(q), X(3)+Rb*sin(q), cBall, 'FaceAlpha',0.35, 'EdgeColor',cBall, 'LineWidth',2);
        d = 200*R.s*R.dir;  n = [-R.dir(2) R.dir(1)]*0.28;        % 沿判定方向的正負 2 倍標準差
        V = [E-d-n; E+d-n; E+d+n; E-d+n];
        patch(b, V(:,1), V(:,2), cText, 'FaceAlpha',0.85, 'EdgeColor','none');
        plot(b, E(1)+[0 0], E(2)+[-.5 .5], '-', 'Color',cBg, 'LineWidth',1);
        b.XLim = E(1)+[-4 4];  b.YLim = E(2)+[-2.25 2.25];  b.DataAspectRatio = [1 1 1];
        plot(b, E(1)-3.7+[0 1], E(2)-1.95*[1 1], '-', 'Color',cText, 'LineWidth',2);  text(b, E(1)-2.55, E(2)-1.95, '1 cm', 'Color',cText, 'FontName',fontN, 'FontSize',11);
        h.lens.Text = '邊緣放大鏡（寬 8 cm）　長條為正負 2 倍標準差';
    end

%% ---------------- 分頁切換 ----------------
    function showTab(k)
        page = k;
        for j = 1:nTab
            if j == k, set(tb(j), 'BackgroundColor',cInput, 'FontColor',cText, 'FontWeight','bold');
            else, set(tb(j), 'BackgroundColor',cBg, 'FontColor',cSub, 'FontWeight','normal'); end
            pg(j).Visible = j == k;
        end
        refresh();
    end

    function refresh()
        if isempty(R) || fresh(page), return, end
        if page > 1 && isempty(pg(page).Children), feval(pickOne(page-1, {@buildImage, @buildSolve, @buildCompare, @buildFilm, @buildHelp})); end
        feval(pickOne(page, {@drawPath, @drawImage, @drawSolve, @drawCompare, @drawFilm, @() 0}));
        fresh(page) = true;
    end

    function f = pickOne(k, F)
        f = F{k};
    end

%% ---------------- 分頁一：球路 ----------------
    function buildPath()
        set(pg(1), 'RowHeight',{'1.75x','1x',28}, 'ColumnWidth',{'1x','1x'});
        ax.solid = axesIn(pg(1), 1, [1 2]);  ax.top = axesIn(pg(1), 2, 1);  ax.side = axesIn(pg(1), 2, 2);
        set(ax.solid, 'Projection','perspective', 'DataAspectRatio',[1 1 1], 'Clipping','on', 'ClippingStyle','rectangle');  ax.solid.XAxis.Visible = 'off';
        ax.solid.YAxis.Visible = 'off';  ax.solid.ZAxis.Visible = 'off';
        enableDefaultInteractivity(ax.solid);  ax.solid.Interactions = rotateInteraction;           % 滑鼠拖曳可旋轉
        g = uigridlayout(pg(1), [1 4], 'ColumnWidth',{72,'1x',150,110}, 'Padding',0, 'ColumnSpacing',10, 'BackgroundColor',cBg);  put(g, 3, [1 2]);
        h.play = key(g, '播放', @onPlay);
        h.pos = uislider(g, 'Limits',[0 1], 'Value',1, 'MajorTicks',[], 'MinorTicks',[], 'ValueChangingFcn',@(~,e) setTime(e.Value), 'ValueChangedFcn',@(s,~) setTime(s.Value));
        h.clock = label(g, '', cText, 14);
        h.rate = drop(g, {'0.05 倍速','0.1 倍速','0.25 倍速','1 倍速'}, @(~,~) 0);  h.rate.Value = '0.1 倍速';
    end

    function ground(a)
        % 地面：草地、紅土、壘線、打擊區、本壘板與投手板（單位 m）
        q = linspace(0,2*pi,73)';  soil = cGnd{2};  chalk = cGnd{3};  f = 0.3048;
        flat = @(x, y, z, c) patch(a, 'XData',x, 'YData',y, 'ZData',z+0*x, 'FaceColor',c, 'EdgeColor','none', 'HandleVisibility','off');
        flat([-16 16 16 -16]', [-8 -8 24 24]', -0.03, cGnd{1});
        flat(13*f*cos(q), 0.2159+13*f*sin(q), -0.02, soil);  flat(9*f*cos(q), 59*f+9*f*sin(q), -0.02, soil);
        for s = [-1 1]
            plot3(a, s*[0.31 14], [0.31 14], [0 0], '-', 'Color',chalk, 'LineWidth',1.4, 'HandleVisibility','off');
            x = s*(yPlate/2 + 6*f/12 + [0 4*f 4*f 0 0]);  y = yPlate/2 + 3*f*[-1 -1 1 1 -1];
            plot3(a, x, y, 0*x, '-', 'Color',chalk, 'LineWidth',1.2, 'HandleVisibility','off');
        end
        b = yPlate/2;  flat([0 b b -b -b]', [0 b 2*b 2*b b]', 0, [.94 .95 .93]);  flat([-.305 .305 .305 -.305]', 60.5*f+[0 0 .152 .152]', 0, [.94 .95 .93]);
        for d = 5:5:15
            plot3(a, [-16 16], [d d], [-.01 -.01], '-', 'Color',cGnd{4}, 'LineWidth',0.8, 'HandleVisibility','off');
            text(a, 3.1, d, 0.02, sprintf('%d m', d), 'Color',cSub, 'FontName',fontN, 'FontSize',11);
        end
    end

    function drawSolid(X, Y)
        a = ax.solid;  clear1(a);  ground(a);  e = zeros(3,1);
        lo = 0.27*P.height;  hi = 0.535*P.height;  b = yPlate/2;
        patch(a, 'XData',b*[-1 1 1 -1], 'YData',P.yp*[1 1 1 1], 'ZData',[lo lo hi hi], 'FaceColor',cYes, 'FaceAlpha',0.10, 'EdgeColor',cYes, 'LineWidth',1.8, 'HandleVisibility','off');
        plot3(a, X(:,1), X(:,2), 0*X(:,3), '-', 'Color',cGnd{5}, 'LineWidth',2.5, 'HandleVisibility','off');      % 球路在地面的投影
        for k = 1:2
            c = P.cam(k);  C = c.C;  plot3(a, C([1 1]), C([2 2]), [0 C(3)], '-', 'Color',cSub, 'LineWidth',1.6, 'HandleVisibility','off');
            q = [-1 -1; 1 -1; 1 1; -1 1; -1 -1].*c.size/2./c.f;  V = C + 1.1*[q ones(5,1)]*c.R/norm([q(1,:) 1]);          % 視野四角錐
            plot3(a, V(:,1), V(:,2), V(:,3), '-', 'Color',cCam{k}, 'LineWidth',1.2, 'HandleVisibility','off');
            for j = 1:4, plot3(a, [C(1) V(j,1)], [C(2) V(j,2)], [C(3) V(j,3)], '-', 'Color',cCam{k}, 'LineWidth',0.8, 'HandleVisibility','off'); end
            h.ray3(k) = plot3(a, nan, nan, nan, '-', 'Color',cCam{k}, 'LineWidth',1.2, 'HandleVisibility','off');
            e(k) = plot3(a, C(1), C(2), C(3), mCam{k}, 'MarkerSize',9, 'MarkerFaceColor',cCam{k}, 'MarkerEdgeColor','none', 'DisplayName',['攝影機' char('一'*(k==1)+'二'*(k==2))]);
        end
        e(3) = plot3(a, X(:,1), X(:,2), X(:,3), '-', 'Color',cBall, 'LineWidth',2.6, 'DisplayName','求得球路');
        e(4) = plot3(a, Y(:,1), Y(:,2), Y(:,3), '--', 'Color',cText, 'LineWidth',1, 'DisplayName','模擬真值');
        h.drop3 = plot3(a, nan, nan, nan, ':', 'Color',cSub, 'LineWidth',1, 'HandleVisibility','off');
        h.ball3 = plot3(a, nan, nan, nan, 'o', 'MarkerSize',10, 'MarkerFaceColor',cBall, 'MarkerEdgeColor',cText, 'HandleVisibility','off');
        campos(a, [9.2 -9.0 6.4]);  camtarget(a, [-0.3 6.6 0.75]);  camup(a, [0 0 1]);  camva(a, 38);
        legend(a, e, 'Position',[0.02 0.80 0.16 0.17], 'TextColor',cText, 'Color',cPanel, 'EdgeColor',cLine, 'FontName',fontC, 'FontSize',11, 'AutoUpdate','off');
    end

    function drawPath()
        tt = linspace(0, R.t, 160)';  X = pathPosition(R.fit, tt);  Y = truthAt(R.T, tt);  drawSolid(X, Y);
        C = vertcat(P.cam.C);  yl = [min([C(:,2); 0])-1.5, max([C(:,2); P.x0(2)])+1.5];
        A = [ax.top ax.side];  col = [1 3];
        for i = 1:2
            a = A(i);  clear1(a);  c = col(i);
            all = [X(:,c); C(:,c); 0];  m = [min(all) max(all)];  m = m + [-1 1]*max(0.4, 0.08*diff(m));
            if i == 2, m(1) = 0; end
            set(a, 'XLim',yl, 'YLim',m);
            plot(a, P.yp*[1 1], m, ':', 'Color',cSub, 'LineWidth',1);
            for k = 1:2
                h.ray(i,k) = plot(a, nan, nan, '-', 'Color',cCam{k}, 'LineWidth',1);
                plot(a, C(k,2), C(k,c), mCam{k}, 'MarkerSize',9, 'MarkerFaceColor',cCam{k}, 'MarkerEdgeColor','none');
            end
            plot(a, X(:,2), X(:,c), '-', 'Color',cBall, 'LineWidth',2.4);  plot(a, Y(:,2), Y(:,c), '--', 'Color',cText, 'LineWidth',1);
            h.ball(i) = plot(a, nan, nan, 'o', 'MarkerSize',8, 'MarkerFaceColor',cBall, 'MarkerEdgeColor',cText);
        end
        name(ax.top, 'y (m)', 'x (m)', '俯視');  name(ax.side, 'y (m)', 'z (m)', '側視，虛線為量測平面');
        setTime(1);
    end

    function setTime(s)
        tNow = s*R.t;  X = pathPosition(R.fit, tNow);  col = [1 3];
        for i = 1:2
            set(h.ball(i), 'XData',X(2), 'YData',X(col(i)));
            for k = 1:2, C = P.cam(k).C;  set(h.ray(i,k), 'XData',[C(2) X(2)], 'YData',[C(col(i)) X(col(i))]); end
        end
        set(h.ball3, 'XData',X(1), 'YData',X(2), 'ZData',X(3));  set(h.drop3, 'XData',X([1 1]), 'YData',X([2 2]), 'ZData',[0 X(3)]);
        for k = 1:2, C = P.cam(k).C;  set(h.ray3(k), 'XData',[C(1) X(1)], 'YData',[C(2) X(2)], 'ZData',[C(3) X(3)]); end
        h.clock.Text = sprintf('%.0f ms　離板 %.2f m', 1000*tNow, X(2));
        if abs(h.pos.Value - s) > 1e-6, h.pos.Value = s; end
    end

    function onPlay(~, ~)
        if playing, playing = false;  return, end
        if isempty(R), return, end
        playing = true;  h.play.Text = '停止';  t0 = tic;  sp = sscanf(h.rate.Value, '%f');
        while playing && isvalid(fig)
            s = min(toc(t0)*sp/R.t, 1);  setTime(s);  drawnow;
            if s >= 1, break, end
        end
        if isvalid(fig), playing = false;  h.play.Text = '播放'; end
    end

%% ---------------- 分頁二：影像 ----------------
    function buildImage()
        set(pg(2), 'RowHeight',{26,'1.35x','1x'}, 'ColumnWidth',{'1x','1x'});
        g = uigridlayout(pg(2), [1 2], 'ColumnWidth',{'1x',130}, 'Padding',0, 'BackgroundColor',cBg);  put(g, 1, [1 2]);
        h.imText = label(g, '', cSub, 13);  h.full = drop(g, {'放大到球路','整個畫面'}, @(~,~) drawImage());
        for k = 1:2
            ax.im(k) = axesIn(pg(2), 2, k);  set(ax.im(k), 'YDir','reverse', 'XAxisLocation','bottom', 'DataAspectRatio',[1 1 1], 'Box','on');
            ax.re(k) = axesIn(pg(2), 3, k);
        end
    end

    function drawImage()
        t = linspace(0, R.t, 200)';  q = linspace(0,2*pi,37)';  zoom = strcmp(h.full.Value, h.full.Items{1});  top = 0;
        for k = 1:2, top = max([top; 1.1*abs(R.fit.res{k}(:)); 3.2*R.fit.sigma; 1e-3]); end          % 兩張殘差圖用同一個縱軸範圍
        for k = 1:2
            a = ax.im(k);  clear1(a);  o = R.obs(k);  who = ['攝影機' char('一'*(k==1)+'二'*(k==2))];
            uv = projectPoint(o.cam, pathPosition(R.fit, t + (k > 1)*R.fit.dt));  rad = ballRadius(o.cam, pathPosition(R.fit, o.t + (k > 1)*R.fit.dt))';
            H(1) = plot(a, reshape([o.uv(:,1)' + rad.*cos(q); nan(1,numel(rad))], [], 1), reshape([o.uv(:,2)' + rad.*sin(q); nan(1,numel(rad))], [], 1), ...
                '-', 'Color',cSub, 'LineWidth',0.8, 'DisplayName','球的大小');
            H(2) = plot(a, uv(:,1), uv(:,2), '-', 'Color',cBall, 'LineWidth',1.4, 'DisplayName','求得球路的投影');
            H(3) = plot(a, o.uv(:,1), o.uv(:,2), mCam{k}, 'MarkerSize',4, 'MarkerFaceColor',cCam{k}, 'MarkerEdgeColor','none', 'DisplayName','影像點');
            if zoom
                b = [min([uv; o.uv]) - 45; max([uv; o.uv]) + 45];  m = mean(b);  w = max([diff(b(:,1)) 1.75*diff(b(:,2)) 260]);
                set(a, 'XLim',m(1)+w/2*[-1 1], 'YLim',m(2)+w/3.5*[-1 1], 'XTickMode','auto', 'YTickMode','auto');
            else
                set(a, 'XLim',[-960 960], 'YLim',[-540 540], 'XTick',-900:300:900, 'YTick',-400:200:400);
            end
            name(a, 'u (像素)', 'v (像素)', sprintf('%s　採用 %d 點', who, numel(o.t)));
            if k == 1, legendIn(a, H, 'southoutside', 'horizontal'); else, legendIn(a, H, 'southoutside', 'horizontal'); end
            b = ax.re(k);  clear1(b);  e = R.fit.res{k};
            plot(b, [0 1000*R.t], [0 0], '-', 'Color',cLine, 'HandleVisibility','off');
            plot(b, [0 1000*R.t], 2*R.fit.sigma*[1 1; -1 -1]', '--', 'Color',cSub, 'HandleVisibility','off');
            E(1) = plot(b, 1000*o.t, e(:,1), 'o', 'MarkerFaceColor',cCam{k}, 'MarkerEdgeColor','none', 'MarkerSize',4.5, 'DisplayName','水平');
            E(2) = plot(b, 1000*o.t, e(:,2), 'x', 'Color',cText, 'MarkerSize',6, 'DisplayName','垂直');
            set(b, 'XLim',[0 1000*max(R.t,0.05)], 'YLim',top*[-1 1]);
            name(b, '時間 (ms)', '影像殘差 (像素)', sprintf('%s的殘差，虛線為正負 2 倍標準誤差', who));  legendIn(b, E, 'southoutside', 'horizontal');
        end
        h.imText.Text = sprintf('畫面 %d x %d 像素，標準誤差 %.3f 像素', P.cam(1).size, R.fit.sigma);
    end

%% ---------------- 分頁三：求解 ----------------
    function buildSolve()
        set(pg(3), 'RowHeight',{24,'1.15x',30,'1x'}, 'ColumnWidth',{'1.1x','1x'}, 'RowSpacing',4);
        put(label(pg(3), '每次迭代：係數的最大相對變化與影像殘差', cText, 14), 1, 1);  put(label(pg(3), '9 個未知數', cText, 14), 1, 2);
        ax.conv = axesIn(pg(3), 2, 1);  h.unk = uihtml(pg(3));  put(h.unk, 2, 2);
        put(label(pg(3), '未知數之間的相關係數（絕對值 0.5 以上標數字）', cText, 14), 3, 2);  ax.cor = axesIn(pg(3), 4, 2);  set(ax.cor, 'YDir','reverse', 'Box','on', 'TickLength',[0 0]);
        g = uigridlayout(pg(3), [1 5], 'ColumnWidth',{'1x',88,64,58,18}, 'Padding',0, 'ColumnSpacing',6, 'BackgroundColor',cBg);  put(g, 3, 1);
        h.zt = label(g, '', cText, 14);  h.zc = drop(g, {'攝影機一','攝影機二'}, @(~,~) drawRow());  h.zk = drop(g, {'水平','垂直'}, @(~,~) drawRow());
        h.zi = uispinner(g, 'Limits',[1 999], 'Value',10, 'RoundFractionalValues','on', 'ValueChangedFcn',@(~,~) drawRow(), 'BackgroundColor',cInput, 'FontColor',cText, 'FontName',fontN);
        label(g, '張', cSub, 12);  h.zrow = uihtml(pg(3));  put(h.zrow, 4, 1);
    end

    function drawSolve()
        a = ax.conv;  clear1(a);  q = R.fit.hist;  n = R.fit.it;  k = (1:n)';  set(a, 'YScale','log');
        H(1) = plot(a, k(2:end), q(2:end,1), '-o', 'Color',cBall, 'LineWidth',1.8, 'MarkerFaceColor',cBall, 'MarkerSize',5, 'DisplayName','係數變化');
        H(2) = plot(a, k, max(q(:,2),1e-12), '-s', 'Color',cCam{1}, 'LineWidth',1.8, 'MarkerFaceColor',cCam{1}, 'MarkerSize',5, 'DisplayName','殘差 (像素)');
        H(3) = plot(a, [0 n+1], [1e-9 1e-9], '--', 'Color',cSub, 'LineWidth',1, 'DisplayName','停止條件');
        lo = min([q(:,1); 1e-9])/20;  set(a, 'XLim',[0.7 n+0.3], 'XTick',1:n, 'YLim',[lo 10*max(q(:))], 'YTick',10.^(-15:3:6), 'YMinorTick','off');
        name(a, '迭代次數', '', sprintf('Z 為 %d x %d，正規方程條件數 %.1f', size(R.fit.Z), R.fit.cond));  legendIn(a, H, 'southoutside', 'horizontal');
        nm = {'出手 x','出手 y','出手 z','初速 x','初速 y','初速 z','阻力係數','側向係數','升力係數'};  un = {'m','m','m','m/s','m/s','m/s','','',''};
        tr = [R.T.X(1,:) R.T.V(1,:) P.c];  D = cell(9,5);  N = numel(R.fit.s);
        for i = 1:9
            g = zeros(1,N);  g(i) = 1/R.fit.s(i);  sd = R.fit.sigma*sqrt(g*cholSolve(R.fit.L, g'));
            D(i,:) = {nm{i}, sprintf('%.4f', R.fit.a(i)), sprintf('%.4f', sd), sprintf('%.4f', tr(i)), un{i}};
        end
        table(h.unk, {'未知數','求得值','標準差','模擬真值','單位'}, D);  drawRow();
        % 相關係數由正規方程的反矩陣算出，接近正負 1 表示兩個未知數不容易分開
        C = zeros(N);  for i = 1:N, g = zeros(N,1);  g(i) = 1;  C(:,i) = cholSolve(R.fit.L, g); end
        C = C(1:9,1:9);  d = sqrt(diag(C));  C = C./(d*d');  b = ax.cor;  clear1(b);
        t = linspace(-1,1,129)';  mid0 = cBg;  lo = cCam{1};  hi = cBall;  ink = cBg;  if ~light, ink = cText; end
        colormap(b, mid0 + max(-t,0).*(lo-mid0) + max(t,0).*(hi-mid0));  imagesc(b, C, [-1 1]);
        sn = {'x0','y0','z0','vx','vy','vz','C_D','C_S','C_L'};  set(b, 'XLim',[.5 9.5], 'YLim',[.5 9.5], 'XTick',1:9, 'YTick',1:9, 'XTickLabel',sn, 'YTickLabel',sn, 'XTickLabelRotation',0);
        for i = 1:9
            for j = 1:9
                if i ~= j && abs(C(i,j)) >= 0.5, text(b, j, i, sprintf('%.2f', C(i,j)), 'Color',ink, 'FontName',fontN, 'FontSize',10, 'HorizontalAlignment','center'); end
            end
        end
    end

    function drawRow()
        % 列出一條方程式：[f q_k - u0 q_3]/Z0 乘上 9 個未知數 = 右側 y
        c = find(strcmp(h.zc.Value, h.zc.Items));  k = find(strcmp(h.zk.Value, h.zk.Items));  N = arrayfun(@(o) numel(o.t), R.obs);
        i = min(h.zi.Value, N(c));  h.zi.Value = i;  j = (c > 1)*2*N(1) + (k-1)*N(c) + i;  z = R.fit.Z(j,:);  a = R.fit.a;
        nm = {'x0','y0','z0','vx','vy','vz','C_D','C_S','C_L'};  D = cell(3,4);
        for m = 1:9, D{m-3*(floor((m-1)/3)), 1+floor((m-1)/3)} = sprintf('%s　%.3f', nm{m}, z(m)); end
        D(:,4) = {sprintf('y　%.3f', R.fit.y(j)); sprintf('Za　%.3f', z(1:9)*a); sprintf('差　%.3f', R.fit.y(j)-z(1:9)*a)};
        uv = 'uv';  h.zt.Text = 'Z 的一列';  s = sprintf('這一張在 %.1f ms 拍到，球心 %s = %.2f 像素。每個影像點有水平、垂直兩列，共 %d 列。差就是影像殘差，求解時使所有殘差的平方和最小。', 1000*R.obs(c).t(i), uv(k), R.obs(c).uv(i,k), size(R.fit.Z,1));
        table(h.zrow, {'位置','速度','空氣力係數','右側'}, D, s);
    end

%% ---------------- 分頁四：比較 ----------------
    function buildCompare()
        set(pg(4), 'RowHeight',{26,118,26,'1x',26}, 'ColumnWidth',{'1x','1x'});
        put(label(pg(4), '同一組影像，三種方法的進壘點', cText, 14), 1, 1);
        g = uigridlayout(pg(4), [1 3], 'ColumnWidth',{'1x',88,88}, 'Padding',0, 'ColumnSpacing',6, 'BackgroundColor',cBg);  put(g, 1, 2);
        label(g, '兩組設定並列', cText, 14);  key(g, '存成甲', @(~,~) storeAs(1));  key(g, '存成乙', @(~,~) storeAs(2));
        h.tabM = uihtml(pg(4));  put(h.tabM, 2, 1);  h.tabS = uihtml(pg(4));  put(h.tabS, 2, 2);
        g = uigridlayout(pg(4), [1 2], 'ColumnWidth',{'1x',130}, 'Padding',0, 'BackgroundColor',cBg);  put(g, 3, 1);
        h.mcText = label(g, '重複模擬：每次換一組雜訊', cSub, 13);  h.many = key(g, '模擬 200 次', @(~,~) runMany(200));
        g = uigridlayout(pg(4), [1 2], 'ColumnWidth',{'1x',150}, 'Padding',0, 'BackgroundColor',cBg);  put(g, 3, 2);
        label(g, '參數掃描：預測標準差', cSub, 13);  h.kind = drop(g, {'兩機夾角','每秒張數','影像雜訊'}, @(~,~) doSweep());
        ax.mc = axesIn(pg(4), 4, 1);  ax.mc.DataAspectRatio = [1 1 1];  ax.sw = axesIn(pg(4), 4, 2);
        h.foot = label(pg(4), '', cSub, 13);  put(h.foot, 5, [1 2]);
    end

    function drawCompare()
        T = R.trueX([1 3]);  M = {'本法',R.X; '等加速度模型',R.lin; '逐格定位＋二次迴歸',R.tri};  D = cell(3,4);
        for i = 1:3
            d = 100*(M{i,2}([1 3]) - T);  D(i,:) = {M{i,1}, sprintf('%.2f',d(1)), sprintf('%.2f',d(2)), sprintf('%.2f',norm(d))};
        end
        table(h.tabM, {'方法','誤差 x','誤差 z','距離 cm'}, D);
        D = cell(2,5);  tag = {'甲','乙'};
        for i = 1:2
            if isempty(saved{i}), D(i,:) = {tag{i},'未儲存','-','-','-'}; else, D(i,:) = [tag(i) saved{i}.row]; end
        end
        table(h.tabS, {'','機位','標準差 cm','條件數','判定'}, [{'目前' ,summary()} ; [D(:,1) arrayfun(@(i) D(i,2:5), (1:2)', 'UniformOutput',false)]]);
        clear1(ax.mc);  name(ax.mc, 'x 誤差 (cm)', 'z 誤差 (cm)', '尚未模擬');  doSweep();
    end

    function c = summary()
        n = strrep({u.cam.Value}, '論文攝影機 ', '');
        c = {sprintf('%s＋%s，%.0f 度', n{1}, n{2}, viewAngle(P.cam(1), P.cam(2))), sprintf('%.2f', 100*norm(R.sd)), sprintf('%.0f', R.fit.cond), h.call.Text};
    end

    function storeAs(i)
        saved{i} = struct('X',R.X, 'row',{summary()});  drawZone();
        if page == 4, drawCompare(); end
    end

    function table(q, head, D, note)
        if nargin < 4, note = ''; end
        sty = sprintf(['body{margin:0;background:%s;color:%s;font:13px Bahnschrift,"Microsoft JhengHei UI"}table{width:100%%;border-collapse:collapse}' ...
            'td,th{padding:4px 6px;border-bottom:1px solid %s;text-align:right;font-weight:400}th,p{color:%s}td:first-child,th:first-child{text-align:left}p{line-height:1.7;margin:10px 6px}'], css{[1 5 4 6]});
        s = '';
        for i = 1:size(D,1)
            c = D(i,:);  if iscell(c{end}), c = [c(1:end-1) c{end}]; end
            s = [s '<tr>' sprintf('<td>%s</td>', c{:}) '</tr>']; %#ok<AGROW>
        end
        q.HTMLSource = ['<html><head><meta charset="utf-8"><style>' sty '</style></head><body><table><tr>' sprintf('<th>%s</th>', head{:}) '</tr>' s '</table><p>' note '</p></body></html>'];
    end

    function runMany(n)
        % 換 n 組雜訊各算一次，比較三種方法的誤差分布
        if strcmp(h.many.Text, '取消'), stopRun = true;  return, end
        stopRun = false;  h.many.Text = '取消';  E = nan(n,6);  q = P;  base = P.seed;
        for i = 1:n
            q.seed = base + i;
            try z = runCase(q);  E(i,:) = 100*[z.X([1 3])-z.trueX([1 3]) z.lin([1 3])-z.trueX([1 3]) z.tri([1 3])-z.trueX([1 3])]; catch, end
            if mod(i,5) == 0, h.mcText.Text = sprintf('已完成 %d / %d', i, n);  drawnow; end
            if stopRun || ~isvalid(fig), break, end
        end
        if ~isvalid(fig), return, end
        h.many.Text = '模擬 200 次';  E = E(~isnan(E(:,1)),:);  h.mcText.Text = sprintf('重複模擬：完成 %d 次', size(E,1));
        if stopRun || isempty(E), return, end
        a = ax.mc;  clear1(a);  col = {cBall, cSub, cCam{2}};  mk = {'o','^','x'};  nm = {'本法','等加速度','逐格定位'};  s = '均方根誤差';
        for i = 3:-1:1
            H(i) = plot(a, E(:,2*i-1), E(:,2*i), mk{i}, 'Color',col{i}, 'MarkerSize',3.5, 'DisplayName',nm{i});
        end
        for i = 1:3, e = E(:,2*i-1:2*i);  s = sprintf('%s　%s %.2f cm', s, nm{i}, sqrt(mean(sum(e.^2,2),'omitnan'))); end
        q = linspace(0,2*pi,73);  sd = 100*R.sd;
        H(4) = plot(a, 2*sd(1)*cos(q), 2*sd(2)*sin(q), '-', 'Color',cText, 'LineWidth',1.2, 'DisplayName','本法 2 倍標準差');
        m = 1.1*max(abs(E(:)));  set(a, 'XLim',[-m m], 'YLim',[-m m]);  name(a, 'x 誤差 (cm)', 'z 誤差 (cm)', '進壘誤差分布');
        uistack(H(4), 'top');  legendIn(a, H, 'southoutside');  a.Legend.NumColumns = 2;  h.foot.Text = s;
        h.rmse = arrayfun(@(i) sqrt(mean(sum(E(:,2*i-1:2*i).^2,2),'omitnan')), 1:3);
    end

    function doSweep(k)
        if nargin, h.kind.Value = h.kind.Items{k}; end
        a = ax.sw;  clear1(a);  q = P;  k = find(strcmp(h.kind.Value, h.kind.Items));  set(a, 'XScale','linear', 'YScale','linear');
        switch k
            case 1                                                % 第二部攝影機繞球路中點移動
                f = @(d) spread(setfield(q, 'cam', [q.cam(1) swingCam(q.cam(1), q.cam(2), d)]));
                x = [6 8 10:5:170 175];  y = arrayfun(f, x);  [~, i] = min(y);  % 先掃描找出最小點所在區間，再用黃金分割
                [b, n] = goldenMin(f, x(max(i-1,1)), x(min(i+1,end)), 0.05);  if f(b) > y(i), b = x(i); end
                H(1) = plot(a, x, y, '-', 'Color',cBall, 'LineWidth',2, 'DisplayName','預測標準差');
                H(2) = plot(a, b, f(b), 'o', 'MarkerSize',8, 'MarkerFaceColor',cYes, 'MarkerEdgeColor','none', 'DisplayName',sprintf('黃金分割 %.1f 度，%d 次', b, n));
                legendIn(a, H, 'southoutside', 'horizontal');  name(a, '兩機水平夾角 (度)', '進壘點標準差 (cm)');  set(a, 'XLim',[0 180], 'YLim',[0 max(y)*1.15]);  h.best = b;
            case 2
                y = arrayfun(@(d) spread(setfield(q, 'fps', d)), fpsList);
                plot(a, fpsList, y, '-o', 'Color',cBall, 'LineWidth',2, 'MarkerFaceColor',cBall);  set(a, 'XScale','log', 'XTick',fpsList, 'XLim',[26 560], 'YLim',[0 max(y)*1.1]);
                name(a, '每秒張數', '進壘點標準差 (cm)');
            case 3
                x = 0:0.5:5;  y = arrayfun(@(d) spread(setfield(q, 'px', d)), x);
                plot(a, x, y, '-', 'Color',cBall, 'LineWidth',2);  plot(a, P.px, spread(q), 'o', 'MarkerSize',8, 'MarkerFaceColor',cYes, 'MarkerEdgeColor','none');
                set(a, 'XLim',[0 5], 'YLim',[0 max(y)*1.1]);  name(a, '影像雜訊 (像素)', '進壘點標準差 (cm)');
        end
        h.sweep = {a.Children(end).XData, a.Children(end).YData};
    end

    function s = spread(q)
        try s = plateSpread(q, R.T); catch, s = nan; end
    end

%% ---------------- 分頁五：影片找球 ----------------
    function buildFilm()
        set(pg(5), 'RowHeight',{30,'1x',100,160,36}, 'ColumnWidth',{'1x','1x'});
        g = uigridlayout(pg(5), [1 3], 'ColumnWidth',{150,190,'1x'}, 'Padding',0, 'ColumnSpacing',10, 'BackgroundColor',cBg);  put(g, 1, [1 2]);
        h.read = key(g, '讀影片並找球', @(~,~) runFilm());  set(h.read, 'BackgroundColor',cBall, 'FontColor',cBg);
        h.kap = uicheckbox(g, 'Text','用已知位置的球校正', 'Value',true, 'FontColor',cText, 'FontName',fontC, 'ValueChangedFcn',@(~,~) useFilm());
        h.fmsg = label(g, '兩部影片由 3D 場景輸出，拍的是預設的四縫線直球', cSub, 13);
        for k = 1:2
            ax.fm(k) = axesIn(pg(5), 2, k);  set(ax.fm(k), 'YDir','reverse', 'XAxisLocation','bottom', 'DataAspectRatio',[1 1 1], 'Box','off');
            ax.cut(k) = axesIn(pg(5), 3, k);  set(ax.cut(k), 'YDir','reverse', 'DataAspectRatio',[1 1 1]);  ax.cut(k).XAxis.Visible = 'off';  ax.cut(k).YAxis.Visible = 'off';
        end
        h.ftab = uihtml(pg(5));  put(h.ftab, 4, [1 2]);  h.fnote = label(pg(5), '', cSub, 13);  h.fnote.WordWrap = 'on';  put(h.fnote, 5, [1 2]);  h.film = [];
    end

    function drawFilm()
        if isempty(h.film)
            table(h.ftab, {'影片','內容'}, {'影片內容','每部攝影機一支：12 張沒有球的背景、球放在 9 個已知位置、整段投球（每秒 120 張）'; '處理順序','背景相減、取最亮的連通區、亮度加權求球心、求解、剔除離群點、校正後再求解'});
            for k = 1:2, name(ax.fm(k), 'u (像素)', 'v (像素)', ['攝影機' char('一'*(k==1)+'二'*(k==2))]);  set(ax.fm(k), 'XLim',[-960 960], 'YLim',[-540 540]); end
        end
    end

    function runFilm()
        % 讀兩部影片：校正、逐張找球，再用同一個求解程式算進壘點
        info = jsondecode(fileread(fullfile(film, '拍攝資料.json')));  setDefault();  p = readInput();  t0 = tic;  h.read.Enable = 'off';  back = onCleanup(@() enable());
        N = size(info.points, 1);
        for k = 1:2
            h.fmsg.Text = sprintf('攝影機%s：開啟影片', char('一'*(k==1)+'二'*(k==2)));  drawnow;  c = p.cam(k);  a = ax.fm(k);  clear1(a);  clear1(ax.cut(k));  b = info.box(k,:);
            for tries = 1:2                             % 讀影片偶爾失敗，重讀一次
                try
                    [uv, ok, v] = videoBalls(fullfile(film, info.video{k}), info.back, N, b, @(i,n,q,f) live(a, b, k, N, i, n, q, f));
                    break
                catch err
                    if tries == 2, rethrow(err), end
                    h.fmsg.Text = sprintf('攝影機%s：讀影片失敗，重讀一次', char('一'*(k==1)+'二'*(k==2)));  clear1(a);  drawnow;  pause(1);
                end
            end
            kap(k,:) = calibrateBall(uv(1:N,:), c, info.points);  i = find(ok & (1:numel(ok))' > N);  t = (i-N-1)/info.fps;
            obs(k) = struct('cam',c, 't',t, 'uv',uv(i,:));  closeUp(ax.cut(k), v, i, N, k);
            title(a, sprintf('攝影機%s　%d 張中找到 %d 張', char('一'*(k==1)+'二'*(k==2)), numel(ok)-N, numel(i)));
        end
        t1 = tic;  ref = runCase(p);  raw = runCase(p, obs);  [good, bad] = trimBad(obs, p);  cut = runCase(p, good);
        cal = runCase(p, trimBad(correctBall(good, cut.fit, kap), p));  cut.ms = 1000*toc(t1);  cal.ms = cut.ms;
        h.film = struct('p',p, 'raw',raw, 'cut',cut, 'cal',cal, 'kap',kap, 'bad',bad);  D = cell(4,8);  Q = {ref, raw, cut, cal};  nm = {'投影位置加亂數','影片找球','剔除離群點','剔除離群點並校正'};  w = {'壞球','無法分辨','好球'};
        for i = 1:4
            z = Q{i};  D(i,:) = {nm{i}, sprintf('%d、%d', numel(z.obs(1).t), numel(z.obs(2).t)), sprintf('%.2f', z.fit.sigma), sprintf('%.2f', 100*z.X(1)), ...
                sprintf('%.2f', 100*z.X(3)), sprintf('%.2f', 100*norm(z.X-z.trueX)), sprintf('%.2f', 200*z.s), w{z.call+2}};
        end
        table(h.ftab, {'球心的來源','張數','標準誤差 像素','x cm','z cm','與真值距離 cm','2 倍標準差 cm','判定'}, D);
        h.fnote.Text = sprintf('球的下半部照不到燈，找到的球心會偏向亮的一側。偏移與球半徑的比例（水平、垂直）：攝影機一 %.3f、%.3f，攝影機二 %.3f、%.3f。', kap');
        h.fmsg.Text = sprintf('完成，%.0f 秒。其他分頁也改用影片的結果，按「計算」復原', toc(t0));  useFilm();
    end

    function closeUp(a, v, i, N, k)
        % 取 6 張放大，十字為求出的球心
        i = i(round(linspace(1, numel(i), 6)));  m = size(v.cut{i(1)}, 1);
        for j = 1:6
            x0 = (j-1)*(m+3);  image(a, 'XData',x0+[0.5 m-0.5], 'YData',[0.5 m-0.5], 'CData',v.cut{i(j)});
            plot(a, x0+v.at(i(j),1), v.at(i(j),2), '+', 'Color',cCam{k}, 'MarkerSize',9, 'LineWidth',1.2);
            text(a, x0+m/2, m+1, sprintf('第 %d 張', i(j)-N), 'Color',cSub, 'FontName',fontC, 'FontSize',11, 'HorizontalAlignment','center', 'VerticalAlignment','top');
        end
        set(a, 'XLim',[0 6*m+15], 'YLim',[0 m+7]);
    end

    function enable(), if isvalid(fig), h.read.Enable = 'on'; end, end

    function live(a, b, k, N, i, n, q, f)
        % 找球時即時更新畫面：先放背景，再逐張加上球與十字
        if i == 0
            image(a, 'XData',b(1)+[0.5 b(3)-0.5]-960, 'YData',b(2)+[0.5 b(4)-0.5]-540, 'CData',f, 'Tag','pic');  plot(a, nan, nan, '+', 'Color',cCam{k}, 'MarkerSize',6, 'Tag','dot');
            set(a, 'XLim',b(1)+[0 b(3)]-960, 'YLim',b(2)+[0 b(4)]-540);  name(a, 'u (像素)', 'v (像素)', ['攝影機' char('一'*(k==1)+'二'*(k==2))]);  drawnow;
        elseif mod(i,5) == 0 || i == n
            q = q(1+N*(i > N):i,:);  set(findobj(a,'Tag','pic'), 'CData',f);  set(findobj(a,'Tag','dot'), 'XData',q(:,1), 'YData',q(:,2));
            if i <= N, s = '校正，已知位置'; else, s = '投球'; end
            h.fmsg.Text = sprintf('攝影機%s：%s，第 %d / %d 張', char('一'*(k==1)+'二'*(k==2)), s, i, n);  drawnow limitrate;
        end
    end

    function useFilm()
        % 把影片的結果放到右側與其他分頁
        if isempty(h.film), return, end
        P = h.film.p;  if h.kap.Value, R = h.film.cal; else, R = h.film.cut; end
        tNow = R.t;  fresh(:) = false;  fresh(5) = true;  set([h.val h.margin], 'FontColor',cText);  showNumbers();  drawZone();  say('目前顯示影片找球的結果。', cYes);
    end

%% ---------------- 分頁六：說明 ----------------
    function buildHelp()
        q = uihtml(pg(6));
        s = {'座標','原點在本壘板尖端，x 向右（捕手視角）、y 指向投手、z 向上，單位 m。'
            '未知數','出手位置、出手速度，以及阻力、側向、升力三個係數，共 9 個；兩機不同步時多 1 個時間差。'
            '求解','影像座標對球路取泰勒一階後，每個像素座標是一條線性方程式。空氣力由前一次的速度以梯形法積分兩次，用正規方程與 Cholesky 分解求最小平方解，重複到係數不變。'
            '進壘點','用割線法求球通過量測平面的時間。標準差由影像殘差與正規方程的反矩陣算出，不需事先知道雜訊大小。'
            '判定','壓線量 = 球半徑 - 球心到好球帶的距離。大於 2 倍標準差判好球，小於負 2 倍判壞球，其餘為無法分辨。2 倍是本專題自訂的門檻。'
            '好球帶','寬 17 吋，上緣為身高的 53.5%，下緣為 27%，在本壘板中間量測，依大聯盟 2026 年電子好球帶。'
            '模擬影像','影像點由四階 Runge-Kutta 產生的球路投影，再加常態雜訊。這一步只提供已知真值的測試資料，不是求解方法。'
            '影片找球','影片由 3D 場景算出。出手前的畫面平均成背景，每張相減後取最亮的連通區，以亮度加權求球心；求解後剔除殘差大於 4 倍標準誤差的點。'
            '資料來源','攝影機 1 至 4 的位置、角度與焦距取自陳佳柔（2026）國立清華大學碩士論文；球種數值為 MLB Statcast 三天公開數值的右投平均。論文只用一部攝影機，本程式用兩部。'};
        b = '';
        for i = 1:size(s,1), b = [b '<dt>' s{i,1} '</dt><dd>' s{i,2} '</dd>']; end %#ok<AGROW>
        g = {'在左側選球種或改數字，按 Enter 就重新計算。';'球路：按播放看球飛行，立體圖可用滑鼠旋轉。';'影像：看兩機的球心與殘差，殘差應落在虛線內。';'求解：看迭代幾次停下，以及方程式的係數。'
            '比較：模擬 200 次看誤差分布；換參數掃描。';'影片找球：直接從兩部影片找球再求解。';'「展示情境」可一次切到壓線球、兩機不同步、兩機太近。'};
        c = sprintf('<li>%s</li>', g{:});
        q.HTMLSource = ['<html><head><meta charset="utf-8"><style>' sprintf('body{margin:0;background:%s;color:%s;font:13.5px/1.6 Bahnschrift,"Microsoft JhengHei UI"}dt{color:%s}', css{[1 5 6]}) ...
            'main{display:grid;grid-template-columns:1.7fr 1fr;gap:30px}h3{font-size:15px;margin:4px 0 8px}dl{display:grid;grid-template-columns:74px 1fr;gap:9px 12px;margin:0}dd{margin:0}ol{margin:0;padding-left:20px}li{margin-bottom:9px}</style></head><body><main><div><h3>方法與假設</h3><dl>' b '</dl></div><div><h3>操作順序</h3><ol>' c '</ol></div></main></body></html>'];
    end

    function onClose(~, ~)
        playing = false;  stopRun = true;  delete(fig);
    end
end
