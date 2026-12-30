function X = pathPosition(r, t)
% 由求得的係數計算時間 t 的位置
[B, base] = pathBasis(r, t);
X = reshape(pagemtimes(B, r.a), 3, [])' + base;
end
