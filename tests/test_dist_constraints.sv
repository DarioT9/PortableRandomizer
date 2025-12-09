class DistTest;
  rand int mode1;
  rand int mode2;
  rand int array1[4];
  rand int array2[3];
  rand int array3[5];

  constraint c_dist {
    mode1 dist { 0 := 5, 1 := 3, 2 := 2 };
    
    mode2 dist { [0:2] := 4, [3:5] := 6, [6:8] := 2 };
    
    foreach(array1[i]) 
      array1[i] dist { 0 := 3, 1 :/ 7 };

    foreach(array2[i]) {
      array2[i] dist { [0:9] := 4, [10:19] := 6 };
    }

    foreach(array3[i]) {
      array3[i] dist { [0:9] := 4, [10:19] :/ 60 };
    }
  }

endclass : DistTest


module test_dist_constraints;

    import "DPI-C" function int getRandom(
        string signal_path,
        int unsigned seed
    );

    import "DPI-C" function void resetRandom(
        string class_name
    );

    import "DPI-C" function void randomizerCleanup();

    static longint unsigned seed = $get_initial_random_seed();

  DistTest t = new();

  int unsigned N_SAMPLES = 100000;
  real tolerance = 0.05;

  // mode1: values 0, 1, 2 with weights 5, 3, 2
  int unsigned count_mode1[3];
  real expected_mode1[3] = '{5, 3, 2};
  
  // mode2: values 0-8 with different weights per range
  int unsigned count_mode2[9];
  real expected_mode2[9] = '{4, 4, 4,     // [0:2] := 4
                              6, 6, 6,     // [3:5] := 6
                              2, 2, 2};    // [6:8] := 2
  
  // array1: values 0, 1 with weights := 3, :/ 7
  int unsigned count_array1[2];
  real expected_array1[2] = '{3, 7};
  
  // array2: values 0-19 with weights per range
  int unsigned count_array2[20];
  real expected_array2[20];
  
  // array3: values 0-19 with mixed weights
  int unsigned count_array3[20];
  real expected_array3[20];

  real total_weight, sum_exp, diff;

  initial begin
    // Initialize array2 expected values
    for (int i = 0; i < 10; i++) 
      expected_array2[i] = 4;      // [0:9] := 4
    for (int i = 10; i < 20; i++) 
      expected_array2[i] = 6;      // [10:19] := 6
    
    // Initialize array3 expected values
    for (int i = 0; i < 10; i++) 
      expected_array3[i] = 4;      // [0:9] := 4
    for (int i = 10; i < 20; i++) 
      expected_array3[i] = 6;      // [10:19] :/ 6 (60 total / 10 values)
    
    $display("========================================================");
    $display("   ENHANCED DISTRIBUTION TEST");
    $display("========================================================");

    run_distribution_test(1'b0); // use_builtin_randomize = false
    
    run_distribution_test(1'b1); // use_builtin_randomize = true

    resetRandom("t");
    
    $finish;
  end

  task run_distribution_test(bit use_builtin_randomize);
    int unsigned total_array1_samples;
    int unsigned total_array2_samples;
    int unsigned total_array3_samples;
    
    if (use_builtin_randomize)
      $display("\n=== TESTING randomize() ===");
    else
      $display("\n=== TESTING getRandom() ===");
    
    count_mode1 = '{default:0};
    count_mode2 = '{default:0};
    count_array1 = '{default:0};
    count_array2 = '{default:0};
    count_array3 = '{default:0};

    repeat (N_SAMPLES) begin
      if (use_builtin_randomize) begin
        assert(t.randomize());
      end else begin
        getRandom("test_dist_constraints.t", seed);
      end
      
      // Count mode1 values
      if (t.mode1 inside {[0:2]})
        count_mode1[t.mode1]++;
      
      // Count mode2 values
      if (t.mode2 inside {[0:8]})
        count_mode2[t.mode2]++;
      
      // Count array1 values
      foreach(t.array1[i]) begin
        if (t.array1[i] inside {[0:1]})
          count_array1[t.array1[i]]++;
      end
      
      // Count array2 values
      foreach(t.array2[i]) begin
        if (t.array2[i] inside {[0:19]})
          count_array2[t.array2[i]]++;
      end
      
      // Count array3 values
      foreach(t.array3[i]) begin
        if (t.array3[i] inside {[0:19]})
          count_array3[t.array3[i]]++;
      end
    end

    // Verify distributions
    verify_distribution("MODE1", count_mode1, expected_mode1, 3, N_SAMPLES);
    verify_distribution("MODE2", count_mode2, expected_mode2, 9, N_SAMPLES);
    
    total_array1_samples = N_SAMPLES * 4;
    total_array2_samples = N_SAMPLES * 3;
    total_array3_samples = N_SAMPLES * 5;
    
    verify_distribution("ARRAY1", count_array1, expected_array1, 2, total_array1_samples);
    verify_distribution("ARRAY2", count_array2, expected_array2, 20, total_array2_samples);
    verify_distribution("ARRAY3", count_array3, expected_array3, 20, total_array3_samples);
  endtask

  task verify_distribution(string name, int unsigned count[], real expected[], int size, int total_samples);
    real observed[];
    real expected_normalized[];
    
    observed = new[size];
    expected_normalized = new[size];
    
    // Calculate observed frequencies
    foreach(count[i]) 
      observed[i] = count[i] / real'(total_samples);
    
    // Normalize expected weights
    sum_exp = 0;
    foreach(expected[i]) sum_exp += expected[i];
    foreach(expected[i]) expected_normalized[i] = expected[i] / sum_exp;

    $display("\n--- %s DISTRIBUTION ---", name);
    foreach(count[i]) begin
      $display("  Value %0d: count=%0d observed=%.4f expected=%.4f",
                i, count[i], observed[i], expected_normalized[i]);
    end

    // Check if distributions match within tolerance
    foreach(count[i]) begin
      diff = observed[i] - expected_normalized[i];
      if (diff < 0) diff = -diff;
      assert(diff < tolerance)
        else $error("%s distribution for value %0d out of tolerance (diff=%.4f)", name, i, diff);
    end
    
    $display("  %s distribution check PASSED", name);
  endtask

endmodule