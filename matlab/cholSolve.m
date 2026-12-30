function x = cholSolve(L, b)
% 先向前代入 L*d = b，再向後代入 L'*x = d
n = numel(b);  d = zeros(n,1);  x = zeros(n,1);
for i = 1:n
    d(i) = (b(i) - L(i,1:i-1)*d(1:i-1))/L(i,i);
end
for i = n:-1:1
    x(i) = (d(i) - L(i+1:n,i)'*x(i+1:n))/L(i,i);
end
end
