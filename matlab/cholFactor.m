function L = cholFactor(A)
% 丘列斯基分解 A = L*L'（講義 1151014 第 7-8 頁）；A 必須對稱正定
n = size(A,1);  L = zeros(n);
for j = 1:n
    d = A(j,j) - L(j,1:j-1)*L(j,1:j-1)';
    if ~(d > 1e-13*abs(A(j,j)))        % 樞紐接近零：資料不足以決定所有未知數
        error('pitch:singular','矩陣不是正定，現有資料無法決定所有未知數');
    end
    L(j,j) = sqrt(d);
    L(j+1:n,j) = (A(j+1:n,j) - L(j+1:n,1:j-1)*L(j,1:j-1)')/L(j,j);
end
end
