function p = defaultInput()
% 一次計算的所有輸入與預設值
[~, val] = pitchTypes();
p = struct('kmh', val(1,1), 'c', val(1,2:4), 'x0', [-0.60 16.45 1.75], 'target', [0.245 0.72], ...
    'cam', [thesisCam(1) thesisCam(2)], 'fps', 120, 'px', 1, 'dt', 0, 'miss', 0, 'seed', 1, 'sync', false, 'height', 1.8, 'yp', 0.4318/2);
end
