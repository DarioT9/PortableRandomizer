class BooleanTest;
  rand bit flag1;
  rand bit flag2;
  rand bit flag3;
  rand bit flag4;
  rand int value;
  rand bit[3:0] nibble;

  constraint c_boolean {
    // At least one flag must be true
    flag1 || flag2;
    
    // Not both flag3 and flag4 can be true simultaneously
    !(flag3 && flag4);
    
    // Value range
    value inside {[0:100]};
    
    // Nibble constraints
    nibble inside {[4'h0:4'hF]};
  }
endclass : BooleanTest

module test_boolean_constraints;

    import "DPI-C" function int getRandom(
        string signal_path,
        int unsigned seed
    );

    import "DPI-C" function void randomizerCleanup();

    static longint unsigned seed = $get_initial_random_seed();

    BooleanTest t = new();
    int unsigned N_SAMPLES = 20;
    
    // Statistics
    int flag_combinations[16]; // 2^4 combinations
    int pass_count_custom = 0;
    int pass_count_native = 0;

    initial begin
        $display("========================================================");
        $display("   BOOLEAN CONSTRAINTS TEST");
        $display("========================================================");

        // Test with custom randomizer
        run_test(1'b0, pass_count_custom);
        
        // Test with native randomize
        run_test(1'b1, pass_count_native);
        
        $display("\n=== RESULTS ===");
        $display("Custom randomizer: %0d/%0d samples passed", pass_count_custom, N_SAMPLES);
        $display("Native randomize:  %0d/%0d samples passed", pass_count_native, N_SAMPLES);
        
        if (pass_count_custom == N_SAMPLES && pass_count_native == N_SAMPLES) begin
            $display("TEST PASSED: All constraints satisfied");
        end else begin
            $display("TEST FAILED: Some constraints violated");
        end
        
        randomizerCleanup();
        $finish;
    end

    task automatic run_test(bit use_builtin, ref int pass_count);
        int violations;
        bit[3:0] flag_combo;
        
        if (use_builtin)
            $display("\n=== TESTING randomize() ===");
        else
            $display("\n=== TESTING getRandom() ===");
        
        // Reset counters
        flag_combinations = '{default: 0};
        
        repeat (N_SAMPLES) begin
            if (use_builtin) begin
                assert(t.randomize());
            end else begin
                assert(getRandom("test_boolean_constraints.t", seed));
            end
            
            violations = 0;
            
            // Track flag combinations
            flag_combo = {t.flag4, t.flag3, t.flag2, t.flag1};
            flag_combinations[flag_combo]++;
            
            // Verify: flag1 || flag2
            if (!(t.flag1 || t.flag2)) begin
                $display("ERROR: flag1 || flag2 violated (flag1=%0b, flag2=%0b)", 
                         t.flag1, t.flag2);
                violations++;
            end
            
            // Verify: !(flag3 && flag4)
            if (t.flag3 && t.flag4) begin
                $display("ERROR: !(flag3 && flag4) violated (flag3=%0b, flag4=%0b)", 
                         t.flag3, t.flag4);
                violations++;
            end
            
            // Verify: value range
            if (!(t.value inside {[0:100]})) begin
                $display("ERROR: value not in [0:100] (value=%0d)", t.value);
                violations++;
            end
            
            // Verify: nibble range
            if (!(t.nibble inside {[4'h0:4'hF]})) begin
                $display("ERROR: nibble not in [0:15] (nibble=%0h)", t.nibble);
                violations++;
            end
            
            if (violations == 0) pass_count++;
        end
        
        $display("\nPassed: %0d/%0d samples", pass_count, N_SAMPLES);
        
        // Display flag combination statistics
        $display("\nFlag combinations (flag4:flag3:flag2:flag1):");
        for (int i = 0; i < 16; i++) begin
            if (flag_combinations[i] > 0) begin
                $display("  %04b: %5d times (%.2f%%)", i[3:0], flag_combinations[i],
                         100.0 * flag_combinations[i] / N_SAMPLES);
            end
        end
        
        // Show impossible combinations due to constraints
        $display("\nImpossible combinations:");
        $display("  0000: flag1 || flag2 violated");
        $display("  0001: flag1 || flag2 violated");
        $display("  1100: !(flag3 && flag4) violated");
        $display("  1101: !(flag3 && flag4) violated");
        $display("  1110: both constraints violated");
        $display("  1111: !(flag3 && flag4) violated");
    endtask

endmodule : test_boolean_constraints
