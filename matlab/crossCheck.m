function crossCheck(inFile, outFile)
% 四個版本互相核對：讀入同一組輸入，逐組計算並寫出 33 個數值
A = readmatrix(inFile, 'FileType','text', 'Delimiter',' ');  f = fopen(outFile,'w','n','UTF-8');  ms = zeros(size(A,1),1);
for i = 1:size(A,1)
    v = A(i,:);  p = defaultInput();
    p.kmh = v(1);  p.c = v(2:4);  p.x0 = v(5:7);  p.target = v(8:9);
    p.cam = [makeCamera(v(10:12), v(13), v(14), v(15:16)) makeCamera(v(17:19), v(20), v(21), v(22:23))];
    p.fps = v(24);  p.px = v(25);  p.dt = v(26);  p.miss = v(27);  p.seed = v(28);  p.sync = v(29) ~= 0;  p.height = v(30);  p.yp = v(31);
    tic
    try
        r = runCase(p);  a = r.fit;
        o = [a.a' a.dt r.t r.X(1) r.X(3) r.v a.rms a.sigma a.cond a.it r.sd r.m r.s r.call r.lin([1 3]) r.tri([1 3]) r.trueX([1 3]) a.m/2 r.dtSd];
        s = lower(strjoin(compose('%.17g', o), ' '));
    catch e
        s = ['錯誤 ' e.message];
    end
    ms(i) = 1000*toc;  fprintf(f, '%s\n', s);
end
fclose(f);  fprintf('%d 組，每組中位數 %.1f ms\n', numel(ms), median(ms));
end
