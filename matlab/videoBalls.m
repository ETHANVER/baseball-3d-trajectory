function [uv, seen, view] = videoBalls(file, back, skip, box, step)
% 讀影片並逐張找球。前 back 張平均成背景，其餘每張找一次球
% uv 為球心（像素，畫面中心為原點），seen 為各張是否找到，box = [左 上 寬 高] 為要處理的範圍
% 前 skip 張是校正用的球，不畫進合成圖；step(i, n, uv, pic) 每張呼叫一次，用來更新畫面
% view.pic 是把各張的球疊在背景上的圖，view.cut 是各張球心附近的小圖，view.at 是球心在小圖上的位置
v = VideoReader(file);  half = [v.Width v.Height]/2;  n = round(v.Duration*v.FrameRate) - back;
r = box(2)+(1:box(4));  c = box(1)+(1:box(3));  S = 0;  S2 = 0;  pic = 0;
for i = 1:back                                 % 背景與雜訊
    A = readFrame(v);  A = A(r,c,:);  L = brightness(A);
    S = S + L/back;  S2 = S2 + L.^2/back;  pic = pic + double(A)/back;
end
sg = sqrt(mean(max(S2 - S.^2, 0), 'all')*back/(back-1));
uv = nan(n,2);  seen = false(n,1);  at = nan(n,2);  cut = cell(n,1);  m = 21;  step(0, n, uv, uint8(pic));
for i = 1:n
    A = readFrame(v);  A = A(r,c,:);
    [p, info] = findBall(brightness(A) - S, sg);
    if ~isempty(p)
        uv(i,:) = box(1:2) + p - half;  seen(i) = true;
        q = min(max(round(p - m/2), 0), box(3:4) - m);  cut{i} = A(q(2)+(1:m), q(1)+(1:m), :);  at(i,:) = p - q;
        if i > skip                            % 把這張的球疊到合成圖
            k = false(size(S));  k(info.px) = true;  k = conv2(double(k), ones(3), 'same') > 0;  pic = max(pic, double(A).*k);
        end
    end
    step(i, n, uv, uint8(pic));
end
view = struct('pic',uint8(pic), 'noise',sg, 'at',at);  view.cut = cut;
end

function L = brightness(A)
% 灰階值換回與亮度成正比的值（sRGB），再依人眼感度加權
persistent T
if isempty(T), q = (0:255)'/255;  T = q/12.92;  i = q > 0.04045;  T(i) = ((q(i)+0.055)/1.055).^2.4;  T = T*[0.2126 0.7152 0.0722]; end
A = double(A) + 1;  R = T(:,1);  G = T(:,2);  B = T(:,3);
L = R(A(:,:,1)) + G(A(:,:,2)) + B(A(:,:,3));
end
