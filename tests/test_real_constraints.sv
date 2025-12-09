class TestReal;
    real x;
    real y;
    real z;
    real w;
endclass : TestReal

module test_real_constraints;

    import "DPI-C" function int getRandom(
        string signal_path,
        int unsigned seed
    );

    import "DPI-C" function void randomizerCleanup();

    static longint unsigned seed = $get_initial_random_seed();

    TestReal t = new();

    // Test parameters
    int unsigned N_SAMPLES = 10000;
    int pass_count_custom = 0;

    // Tolerance for floating-point comparisons
    real tol = 1e-6;

    initial begin
        $display("========================================================");
        $display("   BASIC CONSTRAINTS TEST (REAL VARIABLES, TOLERANCE)");
        $display("========================================================");

        // Test with custom randomizer
        run_test(pass_count_custom);
        
        $display("\n=== RESULTS ===");
        $display("Custom randomizer: %0d/%0d samples passed", pass_count_custom, N_SAMPLES);
        
        if (pass_count_custom == N_SAMPLES) begin
            $display("TEST PASSED: All constraints satisfied");
        end else begin
            $display("TEST FAILED: Some constraints violated");
        end
        
        randomizerCleanup();
        $finish;
    end

    function real real_abs(input real val);
        if (val < 0.0) return -val;
        else return val;
    endfunction


    task automatic run_test(ref int pass_count);
        int violations;
        $display("\n=== TESTING getRandom() ===");
        
        repeat (N_SAMPLES) begin
            assert(getRandom("test_real_constraints.t", seed));
            
            // Verify all constraints
            violations = 0;
            
            if (!(t.x > 10.0)) begin
                $display("ERROR: x > 10 violated (x=%0f)", t.x);
                violations++;
            end
            
            if (!(t.x < 100.0)) begin
                $display("ERROR: x < 100 violated (x=%0f)", t.x);
                violations++;
            end
            
            if (!(t.y >= t.x)) begin
                $display("ERROR: y >= x violated (y=%0f, x=%0f)", t.y, t.x);
                violations++;
            end
            
            if (!(t.y <= 50.0)) begin
                $display("ERROR: y <= 50 violated (y=%0f)", t.y);
                violations++;
            end
            
            if (real_abs((t.x + t.y) - t.z) > tol) begin
                $display("ERROR: (x + y) == z violated (x=%0f, y=%0f, z=%0f, diff=%0f)", t.x, t.y, t.z, real_abs((t.x+t.y)-t.z));
                violations++;
            end
            
            if (!(t.w > 1.0)) begin
                $display("ERROR: w > 1 violated (w=%0f)", t.w);
                violations++;
            end
            
            if (!(t.w < 5.0)) begin
                $display("ERROR: w < 5 violated (w=%0f)", t.w);
                violations++;
            end
            
            if (real_abs(t.w - 3.0) < tol) begin
                $display("ERROR: w != 3 violated (w=%0f)", t.w);
                violations++;
            end
            
            if (violations == 0) pass_count++;
        end
        
        $display("Passed: %0d/%0d samples", pass_count, N_SAMPLES);
    endtask

endmodule
