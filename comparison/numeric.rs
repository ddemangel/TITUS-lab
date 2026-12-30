use std::hint::black_box;

fn compute(name: &str) -> i64 {
    let (a, b, passes) = match name {
        "numeric" => (-16384_i64, -16384_i64, 256),
        "wide" => (40000,40000,256),
        "sum" => (-16384,-16384,256),
        "dot" => (-16384,-8192,128),
        _ => panic!("unknown case"),
    };
    let x: Vec<_> = (a..a+32768).collect();
    let mut total = 0_i64;
    if name == "sum" {
        for _ in 0..passes {
            let xs = black_box(x.as_slice());
            total += xs.iter().copied().sum::<i64>();
        }
    } else if name == "dot" {
        let y: Vec<_> = (b..b+32768).collect();
        for _ in 0..passes {
            // Prevent the optimiser from hoisting identical passes.
            let xs = black_box(x.as_slice());
            let ys = black_box(y.as_slice());
            total += xs.iter().zip(ys.iter()).map(|(&l,&r)|l*r).sum::<i64>();
        }
    } else {
        for _ in 0..passes {
            let xs = black_box(x.as_slice());
            total += xs.iter().map(|&v|v*v).sum::<i64>();
        }
    }
    total
}
fn main(){
    let path=std::env::current_exe().unwrap();
    let stem=path.file_stem().unwrap().to_str().unwrap();
    let name=stem.split('-').last().unwrap();
    println!("{}",compute(name));
}
